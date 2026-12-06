#!/usr/bin/python3
"""Settle Catholic Coin pool rounds on the VPS using the local CATH nodes and wallet."""
import argparse
from contextlib import closing
from datetime import datetime, timezone
import fcntl
import json
import time
from http.client import HTTPException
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
from accounting import ALGORITHMS, MINER_PAYOUT_ATOMS, MAX_GROUP_ROUNDS, Accounting, settle
from commission import Commission
from native_payments import LocalPayoutWallet,PublicPoolValidator,NativeSpendableOutputsUnavailable
from verify_pool_owner import verify as verify_pool_owner
from cath_networks import NETWORKS
from private_wallet import WalletRPC
from sync_cath import genesis, rpc
from processing_worker import pair_reads, round_replica_reads, start_read_metrics, finish_read_metrics
from payout_health import recovery_status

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
        self._adaptive = {}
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
        def read_height(port):
            info = rpc(port, "get_info", timeout=5)
            identity=rpc(port,"get_block_header_by_height",{"height":0},timeout=5)["block_header"]["hash"]
            check(identity == self.network.genesis and self.network.matches_node(info),
                  "Unexpected CATH chain or staking schedule")
            check(type(info["height"]) is int and info["height"]>=1,"Invalid chain height")
            policy=rpc(port,"get_cath_pq_policy",timeout=5)
            check(policy.get("genesis")==self.network.genesis and policy.get("schema_version")==2
                  and policy.get("migration_activation_height")==4657
                  and policy.get("pq_change_activation_height")==4657
                  and policy.get("pq_stake_activation_height")==10000,
                  "Install the complete CATH Native 1.2.0 runtime on both replicas")
            check(info["height"]>=4657 and policy.get("migration_active") is True
                  and policy.get("pq_spend_active") is True and policy.get("pq_change_active") is True,
                  "Synchronize both replicas through PQ activation before starting pool or payouts")
            return info["height"]-1
        height=min(pair_reads(lambda:read_height(self.nodes[0]),lambda:read_height(self.nodes[1])))
        def read_hash(port):
            return rpc(port,"get_block_header_by_height",{"height":height},timeout=5)["block_header"]["hash"]
        hashes=pair_reads(lambda:read_hash(self.nodes[0]),lambda:read_hash(self.nodes[1]))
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
        lanes = tuple(lane for lane in ALGORITHMS if lane in details)
        check(len(lanes) in (2,3) and len(details)==len(lanes) and height>=len(lanes),
              "Invalid native round membership")
        first = height-len(lanes)+1
        primary,secondary=round_replica_reads(rpc,self.nodes,anchor,height,lanes)
        if len(lanes)==2:
            for exported in (primary[0],secondary[0]):
                check(len(exported.get("blocks",[])) == len(lanes) and
                      exported.get("next_height")==height+1 and exported.get("last_block")==last_hash,
                      "Partial round boundary differs from the canonical native round")
        previous = anchor
        for offset,(block_height,lane) in enumerate(zip(range(first,height+1), lanes, strict=True)):
            lane_row = details[lane]
            block = primary[1][offset]
            replica = secondary[1][offset]["block_header"]
            header = block["block_header"]
            check(header["height"] == block_height == lane_row["height"] and
                  header["hash"] == replica["hash"] == lane_row["hash"] and
                  header["prev_hash"] == previous and header["htp_algorithm"] == lane,
                  "Round differs from its canonical blocks")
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
        def tail(port):
            return rpc(port,"get_block_header_by_height",{"height":height},timeout=5)["block_header"]["hash"]
        check(pair_reads(lambda:tail(self.nodes[0]),lambda:tail(self.nodes[1]))==(last_hash,last_hash),
              "Round changed during processing")

    def run_once(self):
        height = self.chain_tip()
        fees = self.commission()
        has_ledger = self.ledger.is_file()
        api = self.wallet()
        result = dict(processing_worker={"read_threads":2,"signers":1},
                      network=self.network.wire_name, genesis=self.network.genesis, height=height,
                      local_nodes=list(self.nodes), wallet_host="127.0.0.1", wallet_port=self.wallet_port,
                      ledger_ready=has_ledger, wallet_identity_verified=api is not None,
                      rounds_mature=0, settled=[])
        if fees:
            result["commission"] = dict(shared_bps=100,solo_bps=200,recipient=fees.recipient)
            result["miner_payout_minimum_atoms"] = MINER_PAYOUT_ATOMS
        if isinstance(api,LocalPayoutWallet):
            api.payout_diagnostics=self._adaptive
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
            count = rd.execute("SELECT COUNT(*) FROM rounds WHERE state IN ('confirmed','signed','broadcast','grouped') AND height<=?",
                               (height - MATURITY + 1,)).fetchone()[0]
            result['paid_rounds'] = rd.execute("SELECT count(*) FROM rounds WHERE state='paid'").fetchone()[0]
            result['pending_journals'] = rd.execute("SELECT count(*) FROM rounds WHERE state IN ('signed','broadcast','grouped')").fetchone()[0]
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
                    group_rounds=MAX_GROUP_ROUNDS,
                    split_on=(NativeSpendableOutputsUnavailable,) if isinstance(api,LocalPayoutWallet) else (),
                    adaptive=self._adaptive,
                    validate_round=lambda a,h,tail,details:self.validate_round(api,a,h,tail,details))
                result["rounds_mature"] = book.db.execute("""SELECT COUNT(*) FROM rounds
                    WHERE state IN ('confirmed','signed','broadcast','grouped') AND height<=?""",
                    (height-MATURITY+1,)).fetchone()[0]
                result['paid_rounds'] = book.db.execute("SELECT count(*) FROM rounds WHERE state='paid'").fetchone()[0]
                result['pending_journals'] = book.db.execute("SELECT count(*) FROM rounds WHERE state IN ('signed','broadcast','grouped')").fetchone()[0]
            finally:
                book.db.close()
        result["state"] = "pending" if result["rounds_mature"] or result["pending_journals"] else "ready"
        result["max_group_rounds"] = MAX_GROUP_ROUNDS
        return result

    def tick(self):
        with (self.state/"worker.lock").open("a") as lock:
            try:
                fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
            except BlockingIOError:
                return {"state":"another_cycle_running"}
            try:
                with (self.state/'status.json').open() as stream:
                    previous=json.loads(stream.read(65537))
            except (OSError,ValueError):
                previous={}
            self._adaptive={}
            previous_adaptive=previous.get("adaptive_payout",{}) if isinstance(previous,dict) else {}
            if isinstance(previous_adaptive,dict) and isinstance(previous_adaptive.get("retry_hint"),dict):
                self._adaptive["prior_retry_hint"]=previous_adaptive["retry_hint"]
            processing,token=start_read_metrics()
            processing_started=time.monotonic()
            try:
                result = self.run_once()
            except (OSError,ValueError,RuntimeError,KeyError,sqlite3.Error,subprocess.SubprocessError,HTTPException) as err:
                # Private wallet replies and transaction metadata must never enter status output.
                result={"state":"unavailable","network":self.network.wire_name,
                        "reason":str(err)[:180] if isinstance(err,InvalidPayment) else type(err).__name__}
                if isinstance(err,NativeSpendableOutputsUnavailable):
                    result["reason_code"]=err.reason_code
            finally:
                finish_read_metrics(token)
            processing["tick_ms"]=round((time.monotonic()-processing_started)*1000.0,3)
            result["processing_worker"]=processing
            self._adaptive.pop("prior_retry_hint",None)
            if self._adaptive:
                result["adaptive_payout"]=self._adaptive
            # Keep progress across retries/restarts; status contains no wallet reply or signed bytes.
            if 'paid_rounds' not in result and isinstance(previous,dict) and type(previous.get('paid_rounds')) is int:
                result['paid_rounds']=previous['paid_rounds']
            result['recovery']=recovery_status(previous,result,int(time.time()))
            result["utc"] = datetime.now(timezone.utc).isoformat()
            atomic_json(self.state/"status.json",result)
            return result

