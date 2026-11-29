"""Follow a CATH public development peer and check every imported round locally."""
import argparse
from contextlib import closing
from dataclasses import dataclass
from http.client import HTTPConnection, HTTPSConnection, HTTPException
import json
import re
import sys
import time
from urllib.parse import urlencode, urlsplit

from sync_cath import HASH, HOST, RESPONSE_LIMIT, SyncError, RpcError, genesis, port_number, rpc

from cath_networks import NETWORKS

GENESIS = NETWORKS["regtest"].genesis
NETWORK = NETWORKS["regtest"].wire_name
MAX_BRANCH_ROUNDS = 512
MAX_BRANCH_HEX = 64 * 1024 * 1024


@dataclass(frozen=True)
class Head:
    height: int  # Number of blocks, including genesis.
    block_hash: str
    work: int

    def outranks(self, other):
        return self.work > other.work or (self.work == other.work and self.block_hash < other.block_hash)


def parse_header(data):
    h, ident, work = (data.get(name) for name in ("height", "hash", "wide_cumulative_difficulty"))
    if (type(h) is not int or not 0 <= h < 2**63 or not isinstance(ident, str) or not HASH.fullmatch(ident)
            or not isinstance(work, str) or not re.fullmatch(r"0x[0-9a-fA-F]{1,32}", work)
            or int(work, 16) < 1):
        raise SyncError("Invalid native header")
    return Head(h + 1, ident, int(work, 16))


class LocalPeer:
    def __init__(self, port, network=NETWORKS["regtest"]):
        self.port = port
        self.network = network

    def tip(self):
        if genesis(self.port) != self.network.genesis or not self.network.matches_node(rpc(self.port, "get_info")):
            raise SyncError("Unexpected CATH network, genesis or staking schedule")
        return parse_header(rpc(self.port, "get_last_block_header")["block_header"])

    def header(self, index):
        return parse_header(rpc(self.port, "get_block_header_by_height", {"height": index})["block_header"])

    def fetch_round(self, height, parent):
        return rpc(self.port, "get_cath_round", {"start_height": height, "previous_block": parent})


class WebPeer:
    def __init__(self, url, node, network=NETWORKS["regtest"]):
        self.network = network
        u = urlsplit(url)
        if (u.scheme != "https" or not u.hostname or u.username or u.password or u.query or u.fragment
                or node not in ("a","b")):
            raise ValueError("Use an HTTPS CATH peer URL and node a or b")
        self.host, self.port, self.path, self.node = u.hostname, u.port, u.path, node

    def get(self, action, **params):
        path = self.path + "?" + urlencode(dict(action=action, node=self.node, **params))
        with closing(HTTPSConnection(self.host, self.port, timeout=30)) as conn:
            conn.request("GET", path, headers={"Accept": "application/json"})
            with conn.getresponse() as response:
                if response.status != 200:
                    raise SyncError(f"Public peer {self.node} returned HTTP {response.status}")
                raw = response.read(RESPONSE_LIMIT + 1)
        if len(raw) > RESPONSE_LIMIT:
            raise SyncError("Public peer response is too large")
        value = json.loads(raw)
        if not isinstance(value, dict) or value.get("network") != self.network.wire_name or value.get("genesis") != self.network.genesis:
            raise SyncError("Unexpected peer network or genesis")
        if self.network.staking_height is not None and value.get("staking_activation_height") != self.network.staking_height:
            raise SyncError("Unexpected CATH staking schedule")
        if self.network.rules_version is not None and value.get("cath_rules_version") != self.network.rules_version:
            raise SyncError("Unexpected CATH consensus rules")
        return value["result"]

    def tip(self):
        return parse_header(self.get("tip"))

    def header(self, index):
        return parse_header(self.get("header", height=index))

    def fetch_round(self, height, parent):
        return self.get("round", height=height, parent=parent)


def common_height(peer, local, first, second):
    low, high = 0, min(first.height, second.height) - 1
    while low < high:
        mid = (low + high + 1) // 2
        if peer.header(mid).block_hash == local.header(mid).block_hash:
            low = mid
        else:
            high = mid - 1
    height = low + 1
    # Two competing rounds can include the same first member. Only rewind to a closed round.
    for count in range(3):
        parent = local.header(height - 1).block_hash
        try:
            local.fetch_round(height, parent)
            return height, parent
        except RpcError:
            if height <= 1:
                raise
            height -= 1
    raise SyncError("Common ancestor is not next to a complete HTP round")


def read_round(peer, pos, parent, end):
    row = peer.fetch_round(pos, parent)
    blocks, txs = row.get("blocks"), row.get("transactions", [])
    nxt, tip = row.get("next_height"), row.get("last_block")
    if (not isinstance(blocks, list) or len(blocks) not in (2, 3) or not isinstance(txs, list)
            or not all(isinstance(x, str) and x for x in (*blocks, *txs))
            or type(nxt) is not int or nxt != pos + len(blocks) or nxt > end.height
            or not isinstance(tip, str) or not HASH.fullmatch(tip)
            or (nxt == end.height and tip != end.block_hash)):
        raise SyncError("Peer returned an incomplete round or changed branch")
    return {"blocks": blocks, "transactions": txs}, nxt, tip


def synchronize_peer(peer, port):
    local = LocalPeer(port, peer.network)
    old, candidate = local.tip(), peer.tip()
    report = dict(genesis=peer.network.genesis, height=old.height, tip=old.block_hash, rounds=0, disconnected=0)
    if old == candidate or not candidate.outranks(old):
        return report
    pos, parent = old.height, old.block_hash
    if pos > candidate.height or peer.header(pos - 1).block_hash != parent:
        pos, parent = common_height(peer, local, old, candidate)
    branch, size = [], 0
    detached = old.height - pos
    while pos < candidate.height:
        payload, nxt, ident = read_round(peer, pos, parent, candidate)
        if detached:
            size += sum(len(x) for values in payload.values() for x in values)
            branch.append(payload)
            if size > MAX_BRANCH_HEX or len(branch) > MAX_BRANCH_ROUNDS:
                raise SyncError("Fork exceeds the atomic branch import window")
            if nxt == candidate.height or peer.header(nxt - 1).outranks(old):
                result = rpc(port, "adopt_cath_branch", {"expected_tip": old.block_hash,
                             "candidate_tip": ident, "rounds": branch}, timeout=180)
                report["disconnected"] = detached
                detached = 0
            else:
                pos, parent = nxt, ident
                report["rounds"] += 1
                continue
        else:
            result = rpc(port, "import_cath_round", payload, timeout=60)
        if (result.get("next_height"), result.get("last_block")) != (nxt, ident):
            raise SyncError("Unexpected local commit acknowledgement")
        report["rounds"] += 1
        pos, parent = nxt, ident
    tip = local.tip()
    if tip != candidate:
        raise SyncError("The independently computed tip or cumulative work differs")
    return dict(report, height=tip.height, tip=tip.block_hash)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--network", choices=NETWORKS, default="regtest")
    src = parser.add_mutually_exclusive_group(required=True)
    src.add_argument("--peer-url")
    src.add_argument("--source-port", type=port_number)
    parser.add_argument("--node", choices=("a","b"), default="a")
    parser.add_argument("--target-port", type=port_number, required=True)
    parser.add_argument("--follow", action="store_true")
    args = parser.parse_args()
    if args.source_port == args.target_port:
        parser.error("The two local ports must differ")
    network = NETWORKS[args.network]
    peer = WebPeer(args.peer_url, args.node, network) if args.peer_url else LocalPeer(args.source_port, network)
    last = None
    while True:
        try:
            result = synchronize_peer(peer, args.target_port)
            if last != result["tip"] or result["rounds"]:
                print(json.dumps(result), flush=True)
            last = result["tip"]
        except (SyncError, OSError, HTTPException, ValueError, KeyError, TypeError) as exc:
            if not args.follow:
                raise
            last = None
            print(f"CATH peer unavailable: {exc}", file=sys.stderr, flush=True)
        if not args.follow:
            return
        time.sleep(5)


if __name__ == "__main__":
    main()
