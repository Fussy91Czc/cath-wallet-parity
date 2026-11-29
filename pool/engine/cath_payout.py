#!/usr/bin/python3
"""Settle Catholic Coin pool rounds on the VPS using the local CATH nodes and wallet."""
import argparse
from contextlib import closing
from datetime import datetime, timezone
import fcntl
import json
import os
from pathlib import Path
import re
import signal
import sqlite3
import stat
import subprocess
import sys
import tempfile
import threading

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE / "klienti/pool"), str(HERE / "klienti"), str(HERE/"owner")]
from accounting import ALGORITHMS, MINER_PAYOUT_ATOMS, Accounting, settle
from commission import Commission
from native_payments import LocalPayoutWallet,PublicPoolValidator
from verify_pool_owner import verify as verify_pool_owner
from cath_networks import NETWORKS
from private_wallet import WalletRPC
from sync_cath import genesis, rpc

MATURITY = 60



class InvalidPayment(ValueError):
    pass


def check(test, message):
    if not test:
        raise InvalidPayment(message)


def atomic_json(path, data):
    with tempfile.NamedTemporaryFile("w", dir=path.parent, delete=False) as stream:
        name = Path(stream.name)
        try:
            os.fchmod(stream.fileno(), 0o600)
            json.dump(data, stream, sort_keys=True)
            stream.write("\n")
            stream.flush()
            os.fsync(stream.fileno())
        except BaseException:
            name.unlink(missing_ok=True)
            raise
    try:
        os.replace(name, path)
    finally:
        name.unlink(missing_ok=True)


def private_file(path):
    mode = path.lstat()
    check(stat.S_ISREG(mode.st_mode) and mode.st_uid == os.geteuid() and
          not mode.st_mode & 0o077, "Invalid private wallet configuration")


class Worker:
    def __init__(self, config, directory, network, nodes, wallet_port):
        self.config = config
        self.directory = directory
        self.state = directory / "payoutd"
        self.state.mkdir(mode=0o700, parents=True, exist_ok=True)
        self.network = network
        self.nodes = nodes
        self.wallet_port = wallet_port
        self.ledger = directory / "pool-work.sqlite3"
        self.wallet_dir = directory / "wallets/pool"
        check(len(set(nodes)) == 2 and wallet_port not in nodes, "Distinct local ports required")

    def chain_tip(self):
        heights = []
        for port in self.nodes:
            info = rpc(port, "get_info", timeout=5)
            check(genesis(port) == self.network.genesis and self.network.matches_node(info),
                  "Unexpected CATH chain or staking schedule")
            heights.append(info["height"] - 1)
        height = min(heights)
        hashes = [rpc(p,"get_block_header_by_height",{"height":height})["block_header"]["hash"] for p in self.nodes]
        check(hashes[0] == hashes[1], "CATH replicas disagree")
        return height

    def wallet(self):
        address = self.pool_address()
        for file in ("cath.keys", "wallet.pass"):
            private_file(self.wallet_dir / file)
        return LocalPayoutWallet(self.config.cli, self.config.cli_sha256, self.wallet_dir,
                                self.nodes[0], self.config.lib, address, self.nodes[1])

    def pool_address(self):
        address_file=self.state/"pool-address.txt"
        proof_file=self.state/"owner-proof.json"
        private_file(address_file)
        private_file(proof_file)
        address=address_file.read_text().strip()
        check(verify_pool_owner(json.loads(proof_file.read_text()))==address,"Wrong payout ownership proof")
        return address

    def public_validator(self):
        if self.network.name=="mainnet":
            return PublicPoolValidator(self.pool_address())
        return self.wallet()

    def commission(self):
        path = self.state / "commission.json"
        if not path.exists():
            check(self.network.name != "mainnet", "Missing mainnet commission policy")
            return None
        private_file(path)
        return Commission.from_file(path, self.network)

    def validate_round(self, api, anchor, height, last_hash, details):
        check(set(details) == set(ALGORITHMS) and height >= 3, "Incomplete three-algorithm round")
        previous = anchor
        for block_height,lane in zip(range(height-2,height+1), ALGORITHMS, strict=True):
            lane_row = details[lane]
            block = rpc(self.nodes[0],"get_block",{"height":block_height})
            replica = rpc(self.nodes[1],"get_block_header_by_height",{"height":block_height})["block_header"]
            header = block["block_header"]
            check(header["height"] == block_height == lane_row["height"] and
                  header["hash"] == replica["hash"] == lane_row["hash"] and
                  header["prev_hash"] == previous and header["htp_algorithm"] == lane,
                  "Round differs from the canonical three blocks")
            txid = block["miner_tx_hash"]
            tx = json.loads(block["json"])["miner_tx"]
            amount = tx["vout"][0]["amount"]
            check(tx["vin"][0].get("gen",{}).get("height") == block_height and
                  isinstance(amount,int) and amount > 0 and amount == lane_row["reward"],
                  "Reward differs from the native miner output")
            if isinstance(api,LocalPayoutWallet):
                owned=api.owns_miner_output(txid,block_height,amount)
            else:
                receipt=api.call("get_transfer_by_txid",txid=txid)["transfer"]
                owned=(receipt["type"]=="block" and receipt["txid"]==txid and
                       receipt["height"]==block_height and receipt["amount"]==amount)
            check(owned,"Local wallet does not own the recorded miner reward")
            previous = header["hash"]
        check(previous == last_hash, "Incorrect last round block")
        check(self.chain_tip() - height + 1 >= MATURITY, "Round no longer mature on both replicas")

    def run_once(self):
        height = self.chain_tip()
        fees = self.commission()
        has_ledger = self.ledger.is_file()
        api = self.wallet()
        result = dict(network=self.network.wire_name, genesis=self.network.genesis, height=height,
                      local_nodes=list(self.nodes), wallet_host="127.0.0.1", wallet_port=self.wallet_port,
                      ledger_ready=has_ledger, wallet_identity_verified=api is not None,
                      rounds_mature=0, settled=[])
        if fees:
            result["commission"] = dict(shared_bps=100,solo_bps=200,recipient=fees.recipient)
            result["miner_payout_minimum_atoms"] = MINER_PAYOUT_ATOMS
        if isinstance(api,LocalPayoutWallet):
            result.update(wallet_interface="local_cli",pool_address=api.address)
            del result["wallet_port"],result["wallet_host"]
        missing = []
        if not has_ledger:
            missing.append("pool_ledger")
        if api is None:
            missing.append("local_payout_wallet")
        if missing:
            result.update(state="waiting", missing=missing)
            return result
        with closing(sqlite3.connect(self.ledger.as_uri()+"?mode=ro",uri=True)) as rd:
            count = rd.execute("SELECT COUNT(*) FROM rounds WHERE state IN ('confirmed','signed','broadcast') AND height<=?",
                               (height - MATURITY + 1,)).fetchone()[0]
        result["rounds_mature"] = count
        if count:
            if isinstance(api,LocalPayoutWallet):
                api.refresh()
            else:
                api.call("refresh")
            book = Accounting(self.ledger)
            try:
                result["settled"] = settle(book,self.nodes[0],api,maturity=MATURITY,commission=fees,
                    local_wallet=isinstance(api,LocalPayoutWallet),
                    validate_round=lambda a,h,tail,details:self.validate_round(api,a,h,tail,details))
            finally:
                book.db.close()
        result["state"] = "ready"
        return result

    def tick(self):
        with (self.state/"worker.lock").open("a") as lock:
            try:
                fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
            except BlockingIOError:
                return {"state":"another_cycle_running"}
            try:
                result = self.run_once()
            except (OSError,ValueError,RuntimeError,KeyError,sqlite3.Error) as err:
                # Private wallet replies and transaction metadata must never enter status output.
                result={"state":"unavailable","network":self.network.wire_name,
                        "reason":str(err)[:180] if isinstance(err,InvalidPayment) else type(err).__name__}
            result["utc"] = datetime.now(timezone.utc).isoformat()
            atomic_json(self.state/"status.json",result)
            return result


