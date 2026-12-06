#!/usr/bin/env python3
"""Independent CATH pool, with native signing isolated from the public Stratum process."""
import argparse
import asyncio
import fcntl
import hashlib
import ipaddress
import json
import os
from pathlib import Path
import re
import sys
import time

ENGINE = Path(__file__).resolve().with_name("engine")
sys.path.insert(0, str(ENGINE))
from cath_payout import Worker, private_file
from accounting import Accounting
from cath_networks import NETWORKS
from commission import MAIN_RECIPIENT
from native_identity import identity, write_once
from native_payments import PublicPoolValidator
from pow import ProofOfWork, RandomX
from public_pool import PublicPool
from verify_pool_owner import verify

NET = NETWORKS["mainnet"]


class Settings:
    def __init__(self, path):
        data = json.loads(path.read_text())
        def here(name):
            return (path.resolve().parent / Path(data[name]).expanduser()).resolve()
        self.directory = here("runtime") / "mainnet"
        self.cli = here("wallet_cli")
        self.lib = here("node_libraries")
        self.randomx = here("randomx_library")
        self.feed = here("public_feed")
        self.cli_sha256 = data["wallet_cli_sha256"]
        self.nodes = tuple(data["node_ports"])
        dirs=data.get("node_data_dirs")
        if not isinstance(dirs,list) or len(dirs)!=2 or not all(isinstance(d,str) for d in dirs):
            raise ValueError("Install or prepare the 1.2.0 operator configuration with both replica directories")
        self.node_data_dirs=tuple((path.resolve().parent / Path(d).expanduser()).resolve() for d in dirs)
        if len(set(self.node_data_dirs))!=2:raise ValueError("Choose distinct replica directories")

        self.ports = tuple(data["stratum_ports"])
        self.bind = str(ipaddress.IPv4Address(data["bind"]))
        ports = self.nodes + self.ports + (data["reserved_wallet_port"],)
        self.reserved = data["reserved_wallet_port"]
        if len(self.nodes) != 2 or len(self.ports) != 3 or len(set(ports)) != len(ports) or any(type(x) is not int or not 0 < x < 65536 for x in ports):
            raise ValueError("Choose two node ports, three Stratum ports and one distinct reserved port")
        if data["commission_recipient"] != MAIN_RECIPIENT or not re.fullmatch("[0-9a-f]{64}", self.cli_sha256):
            raise ValueError("Confirm the published fee recipient and SHA-256 of your reviewed CLI")
        if self.feed.is_relative_to(self.directory) or self.feed == self.directory:
            raise ValueError("Keep the public statistics directory outside private pool state")

    def check_cli(self):
        with self.cli.open("rb") as f:
            if hashlib.file_digest(f, "sha256").hexdigest() != self.cli_sha256:
                raise ValueError("Local signer checksum differs from the reviewed build")


def provision(worker, config):
    config.check_cli()
    worker.chain_tip()
    wallet = worker.wallet_dir
    with (worker.state / "provision.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        if ((worker.state / "pool-address.txt").exists() or worker.ledger.exists()) and not (wallet / "cath.keys").is_file():
            raise ValueError("Restore the original payout wallet before continuing")
        wallet.mkdir(parents=True, exist_ok=True, mode=0o700)
        if wallet.is_symlink() or wallet.stat().st_mode & 0o077:
            raise ValueError("Use a private, local wallet directory (0700)")
        proof = identity(config, wallet)
        if verify(proof) != proof["address"]:
            raise ValueError("Native payout identity failed verification")
        fmt = lambda value: json.dumps(value, sort_keys=True, indent=2) + "\n"
        write_once(worker.state / "owner-proof.json", fmt(proof))
        write_once(worker.state / "pool-address.txt", proof["address"] + "\n")
        write_once(worker.state / "commission.json", fmt({"format":"CATH-POOL-COMMISSION-1",
            "genesis":NET.genesis, "recipient":MAIN_RECIPIENT, "shared_bps":100, "solo_bps":200}))
        return {"payout_address": worker.pool_address(), "commission_recipient": MAIN_RECIPIENT}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("provision", "check", "serve", "payouts", "mempool"))
    parser.add_argument("--config", type=Path, required=True)
    parser.add_argument("--once", action="store_true", help="One settlement pass")
    args = parser.parse_args()
    os.umask(0o077)
    config = Settings(args.config)
    if args.action == "mempool":
        from mempool_sync import serve
        raise SystemExit(serve(config,args.once))
    worker = Worker(config, config.directory, NET, config.nodes, config.reserved)
    if args.action == "provision":
        print(json.dumps(provision(worker, config)))
        return
    height = worker.chain_tip()
    address = worker.pool_address()
    fees = worker.commission()
    if args.action == "check":
        print(json.dumps({"network":NET.wire_name, "height":height, "genesis":NET.genesis,
                          "address":address, "commission_recipient":fees.recipient}))
        return
    if args.action == "payouts":
        config.check_cli()
        while True:
            result = worker.tick()
            if args.once:
                print(json.dumps(result))
                if result.get("state") not in ("ready", "waiting", "pending", "another_cycle_running"):
                    raise SystemExit(1)
                return
            time.sleep(20)
    config.feed.parent.mkdir(parents=True, exist_ok=True)
    validator = PublicPoolValidator(address)
    with RandomX(config.randomx, bytes.fromhex(NET.genesis)) as rx:
        book = Accounting(worker.ledger)
        try:
            pool = PublicPool(config.nodes[0], address, ProofOfWork(rx), book, validator,
                              seed=NET.genesis, network=NET, commission=fees)
            asyncio.run(pool.serve(config.bind, config.ports, config.feed, external_payouts=True))
        finally:
            book.db.close()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
    except (ValueError, OSError, KeyError, RuntimeError) as error:
        sys.exit(f"CATH pool: {error}")
