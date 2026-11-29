#!/usr/bin/env python3
"""Run or inspect a local CATH mainnet replica. The peer transports complete HTP rounds over HTTPS."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
from urllib.request import Request, urlopen

GENESIS = "699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb"
PUBLIC_PEER = "https://lajkto.eu/cath/mainnet/native-peer.php"


def rpc(port, method, params=None):
    data = json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": params or {}}).encode()
    request = Request(f"http://127.0.0.1:{port}/json_rpc", data, {"Content-Type": "application/json"})
    with urlopen(request, timeout=10) as response:
        return json.load(response)["result"]


def check(port):
    info = rpc(port, "get_info")
    header = rpc(port, "get_block_header_by_height", {"height": 0})["block_header"]
    if (header["hash"], info["nettype"], info["cath_rules_version"], info["cath_staking_activation_height"]) != (GENESIS, "mainnet", 1, 10000):
        raise ValueError("Wrong CATH network, genesis or consensus parameters")
    return {"genesis": GENESIS, "height": info["height"] - 1, "tip": info["top_block_hash"],
            "rules": 1, "staking_height": 10000}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("run", "check", "sync", "follow"))
    parser.add_argument("--bundle", type=Path, default=Path("CATH-Node-1.0.0-rc1"))
    default_data = (Path(os.environ["LOCALAPPDATA"]) / "Catholic-Coin-CATH" / "mainnet-node"
                    if os.name == "nt" else Path.home() / ".local/share/cath-mainnet")
    parser.add_argument("--data", type=Path, default=default_data)
    parser.add_argument("--rpc", type=int, default=39471)
    parser.add_argument("--p2p", type=int, default=39470)
    parser.add_argument("--zmq", type=int, default=39472)
    parser.add_argument("--peer", default=PUBLIC_PEER)
    parser.add_argument("--node", choices=("a", "b"), default="a")
    opt = parser.parse_args()
    ports = (opt.p2p, opt.rpc, opt.zmq)
    if len(set(ports)) != 3 or any(not 0 < port < 65536 for port in ports):
        parser.error("Choose three distinct ports from 1 to 65535")
    bundle = opt.bundle.expanduser().resolve()
    if opt.action == "check":
        print(json.dumps(check(opt.rpc), indent=2))
        return 0
    if opt.action in ("sync", "follow"):
        check(opt.rpc)
        cmd = [sys.executable, str(bundle / "klienti/cath_peer.py"), "--network", "mainnet",
               "--peer-url", opt.peer, "--node", opt.node, "--target-port", str(opt.rpc)]
        if opt.action == "follow":
            cmd.append("--follow")
        if os.name == "nt":
            return subprocess.call(cmd)
        os.execv(sys.executable, cmd)
    launcher = bundle / "bin/cathd.exe" if os.name == "nt" else bundle / "cath-node"
    version = subprocess.check_output([str(launcher), "--version"], text=True)
    if "CATH Native 1.0.0 (mainnet)" not in version:
        raise ValueError("The package does not identify itself as CATH Native 1.0.0 (mainnet)")
    os.umask(0o077)
    data = opt.data.expanduser().resolve()
    data.mkdir(parents=True, exist_ok=True, mode=0o700)
    marker = data / "cath-genesis"
    if not marker.exists():
        if any(data.iterdir()):
            raise ValueError("Choose an empty directory for a new replica")
        with marker.open("x") as f:
            f.write(GENESIS + "\n")
    elif marker.read_text().strip() != GENESIS:
        raise ValueError("Data directory belongs to a different chain")
    args = [str(launcher), "--offline", "--non-interactive", "--data-dir", str(data),
            "--p2p-bind-ip", "127.0.0.1", "--p2p-bind-port", str(opt.p2p),
            "--rpc-bind-ip", "127.0.0.1", "--rpc-bind-port", str(opt.rpc),
            "--rpc-ssl", "disabled", "--no-zmq", "--zmq-rpc-bind-ip", "127.0.0.1",
            "--zmq-rpc-bind-port", str(opt.zmq), "--disable-dns-checkpoints",
            "--check-updates", "disabled", "--max-concurrency", "2",
            "--log-file", str(data / "cath.log"), "--max-log-file-size", "5000000", "--max-log-files", "2"]
    if os.name == "nt":
        return subprocess.call(args)
    os.execv(str(launcher), args)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (ValueError, OSError, KeyError, subprocess.SubprocessError) as error:
        sys.exit(f"CATH node: {error}")
