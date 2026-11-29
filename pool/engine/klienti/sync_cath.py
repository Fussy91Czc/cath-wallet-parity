"""Synchronize closed HTP rounds between two local CATH Native regtest nodes."""
import argparse
from contextlib import closing
from dataclasses import dataclass
from http.client import HTTPConnection
import json
import re
import sys
import time

HOST = "127.0.0.1"
RESPONSE_LIMIT = 72 * 1024 * 1024
HASH = re.compile(r"[0-9a-f]{64}")


class SyncError(RuntimeError):
    pass


class RpcError(SyncError):
    pass


def rpc(port, method, params=None, timeout=45):
    body = json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": params or {}})
    with closing(HTTPConnection(HOST, port, timeout=timeout)) as connection:
        connection.request("POST", "/json_rpc", body, {"Content-Type": "application/json"})
        with connection.getresponse() as response:
            if response.status != 200:
                raise RpcError(f"{method} on port {port}: HTTP {response.status}")
            raw = response.read(RESPONSE_LIMIT + 1)
    if len(raw) > RESPONSE_LIMIT:
        raise RpcError(f"{method} response exceeds the local size limit")
    data = json.loads(raw)
    if not isinstance(data, dict):
        raise RpcError(f"{method} returned an invalid JSON-RPC response")
    if "error" in data:
        error = data["error"]
        message = error.get("message", "RPC failed") if isinstance(error, dict) else "RPC failed"
        raise RpcError(f"{method} on port {port}: {message}")
    result = data.get("result")
    if not isinstance(result, dict) or result.get("status") != "OK":
        raise RpcError(f"{method} on port {port} did not return a ready node")
    return result


@dataclass(frozen=True)
class Tip:
    height: int
    block_hash: str


def node_tip(port):
    info = rpc(port, "get_info")
    height, block_hash = info.get("height"), info.get("top_block_hash")
    if info.get("nettype") != "fakechain":
        raise SyncError(f"Port {port} must belong to a local CATH regtest")
    if type(height) is not int or height < 1 or not isinstance(block_hash, str) or not HASH.fullmatch(block_hash):
        raise SyncError(f"Port {port} reported an invalid chain tip")
    return Tip(height, block_hash)


def genesis(port):
    reply = rpc(port, "get_block_header_by_height", {"height": 0})
    block_hash = reply["block_header"]["hash"]
    if not isinstance(block_hash, str) or not HASH.fullmatch(block_hash):
        raise SyncError(f"Port {port} returned an invalid genesis hash")
    return block_hash


def synchronize(source, target):
    if source == target:
        raise SyncError("Source and destination must use different ports")
    expected = node_tip(source)
    present = node_tip(target)
    starting_height = present.height
    chain_id = genesis(source)
    if genesis(target) != chain_id:
        raise SyncError("Source and destination have different genesis hashes")
    if present.height > expected.height:
        raise SyncError("The source is behind the destination")

    rounds = 0
    confirmed_transactions = 0
    while present.height < expected.height:
        response = rpc(source, "get_cath_round",
                       {"start_height": present.height, "previous_block": present.block_hash})
        blocks = response.get("blocks", [])
        transactions = response.get("transactions", [])
        next_height, block_hash = response.get("next_height"), response.get("last_block")
        if (not isinstance(blocks, list) or len(blocks) not in (2, 3)
                or not isinstance(transactions, list)
                or any(not isinstance(blob, str) or not blob for blob in blocks + transactions)
                or next_height != present.height + len(blocks)
                or next_height > expected.height
                or not isinstance(block_hash, str) or not HASH.fullmatch(block_hash)):
            raise SyncError("Source did not return a complete round within the requested range")
        if next_height == expected.height and block_hash != expected.block_hash:
            raise SyncError("The source changed its chain tip during synchronization")

        result = rpc(target, "import_cath_round", {"blocks": blocks, "transactions": transactions})
        if (result.get("next_height"), result.get("last_block")) != (next_height, block_hash):
            raise SyncError("The destination reported a different committed round")
        present = Tip(next_height, block_hash)
        rounds += 1
        confirmed_transactions += len(transactions)

    if present != expected or node_tip(target) != expected:
        raise SyncError("The two nodes have different blocks at the expected tip")

    return {"genesis": chain_id, "start_height": starting_height,
            "height": present.height, "tip_hash": present.block_hash,
            "rounds_imported": rounds, "miner_blocks_imported": present.height - starting_height,
            "confirmed_transactions_imported": confirmed_transactions}


def port_number(raw):
    value = int(raw)
    if not 1 <= value <= 65535:
        raise argparse.ArgumentTypeError("Port must be between 1 and 65535")
    return value


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--source-port", type=port_number, required=True)
    cli.add_argument("--target-port", type=port_number, required=True)
    cli.add_argument("--follow", action="store_true", help="Repeat every five seconds")
    args = cli.parse_args()
    first = True
    try:
        while True:
            try:
                result = synchronize(args.source_port, args.target_port)
                if first or result["rounds_imported"]:
                    print(json.dumps(result), flush=True)
                first = False
            except OSError as error:
                if not args.follow:
                    raise
                print(f"CATH sync connection: {error}", file=sys.stderr, flush=True)
            if not args.follow:
                return 0
            time.sleep(5)
    except KeyboardInterrupt:
        return 0
    except (OSError, SyncError, ValueError, KeyError, TypeError) as error:
        print(f"CATH sync: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
