#!/usr/bin/env python3
"""Run or inspect a local CATH mainnet replica. The peer transports complete HTP rounds over HTTPS."""
import argparse
import contextlib
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import sys
import tempfile
import time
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


def runtime_environment(bundle):
    env = os.environ.copy()
    key = "PATH" if os.name == "nt" else "LD_LIBRARY_PATH"
    local = bundle / ("bin" if os.name == "nt" else "lib")
    env[key] = str(local) + (os.pathsep + env[key] if env.get(key) else "")
    return env


def daemon_command(launcher, data, ports):
    p2p, rpc_port, zmq = (str(port) for port in ports)
    return [str(launcher), "--offline", "--non-interactive", "--data-dir", str(data),
            "--p2p-bind-ip", "127.0.0.1", "--p2p-bind-port", p2p,
            "--rpc-bind-ip", "127.0.0.1", "--rpc-bind-port", rpc_port,
            "--rpc-ssl", "disabled", "--no-zmq", "--zmq-rpc-bind-ip", "127.0.0.1",
            "--zmq-rpc-bind-port", zmq, "--disable-dns-checkpoints",
            "--check-updates", "disabled", "--max-concurrency", "2",
            "--log-file", str(data / "cath.log"), "--max-log-file-size", "5000000",
            "--max-log-files", "2"]


def wait_for_node(process, port):
    deadline = time.monotonic() + 90
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"CATH daemon exited with status {process.returncode}")
        try:
            check(port)
            if process.poll() is None:
                return
        except (OSError, ValueError, KeyError):
            pass
        time.sleep(0.5)
    raise RuntimeError("CATH mainnet RPC did not become ready")


def free_local_ports():
    with contextlib.ExitStack() as sockets:
        reserved = [sockets.enter_context(socket.socket()) for _ in range(3)]
        for server in reserved:
            server.bind(("127.0.0.1", 0))
        return tuple(server.getsockname()[1] for server in reserved)


def request_stop(port):
    request = Request(f"http://127.0.0.1:{port}/stop_daemon", b"{}", {"Content-Type": "application/json"})
    with urlopen(request, timeout=5) as response:
        if json.load(response).get("status") != "OK":
            raise RuntimeError("CATH daemon rejected the shutdown request")


def stop_candidate(process, port):
    if process.poll() is not None:
        return
    try:
        request_stop(port)
        process.wait(30)
        return
    except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired):
        pass
    if process.poll() is None:
        process.terminate()
    try:
        process.wait(30)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()


def update_on_start(bundle, base, data, ports):
    from updates import NodeUpdates

    env = runtime_environment(bundle)
    updater = NodeUpdates(data / ".node-updates", env)
    # The bundled 1.1.0 release is signed feed serial 2. Never fall back
    # to an older cached daemon when upgrading the base bundle.
    serial, previous = updater.current()
    previous = previous if previous is not None and serial >= 2 else base
    try:
        candidate = updater.check(max(2, serial))
    except (OSError, ValueError, TypeError, KeyError, subprocess.SubprocessError) as error:
        print(f"CATH update deferred: {error}", file=sys.stderr, flush=True)
        return previous

    if candidate is None:
        return previous
    revision, executable, checksum = candidate
    try:
        with tempfile.TemporaryDirectory(prefix="cath-node-preflight-") as work:
            test_ports = free_local_ports()
            process = subprocess.Popen(daemon_command(executable, Path(work), test_ports),
                                       env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                wait_for_node(process, test_ports[1])
            finally:
                stop_candidate(process, test_ports[1])
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        print(f"CATH update {revision} failed preflight: {error}", file=sys.stderr, flush=True)
        return previous

    try:
        process = subprocess.Popen(daemon_command(executable, data, ports), env=env)
    except OSError as error:
        print(f"CATH update {revision} could not start: {error}", file=sys.stderr, flush=True)
        return previous
    accepted = False
    shutdown = False

    def request_shutdown(*_):
        nonlocal shutdown
        shutdown = True
        stop_candidate(process, ports[1])

    handlers = {name: signal.signal(name, request_shutdown) for name in (signal.SIGINT, signal.SIGTERM)}
    try:
        wait_for_node(process, ports[1])
        if not shutdown:
            updater.commit(revision, checksum)
            print(f"CATH node release {revision} is active.", flush=True)
            accepted = True
            return process.wait()
        return process.wait()
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        if shutdown:
            return process.wait()
        print(f"CATH update {revision} stopped before acceptance: {error}", file=sys.stderr, flush=True)
        return previous
    finally:
        try:
            if not accepted:
                stop_candidate(process, ports[1])
        finally:
            for name, handler in handlers.items():
                signal.signal(name, handler)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("run", "check", "sync", "follow"))
    parser.add_argument("--bundle", type=Path, default=Path("CATH-Node-1.1.0"))
    default_data = (Path(os.environ["LOCALAPPDATA"]) / "Catholic-Coin-CATH" / "mainnet-node"
                    if os.name == "nt" else Path.home() / ".local/share/cath-mainnet")
    parser.add_argument("--data", type=Path, default=default_data)
    parser.add_argument("--rpc", type=int, default=39471)
    parser.add_argument("--p2p", type=int, default=39470)
    parser.add_argument("--zmq", type=int, default=39472)
    parser.add_argument("--peer", default=PUBLIC_PEER)
    parser.add_argument("--node", choices=("a", "b"), default="a")
    parser.add_argument("--auto-update", action="store_true",
                        help="Check and install compatible signed daemon updates when starting a replica")
    opt = parser.parse_args()
    if opt.auto_update and opt.action != "run":
        parser.error("--auto-update is available only with run")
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
    if "CATH Native 1.1.0 (mainnet)" not in version:
        raise ValueError("This launcher requires the CATH Native 1.1.0 (mainnet) bundle")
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
    if opt.auto_update:
        selected = update_on_start(bundle, launcher, data, ports)
        if isinstance(selected, int):
            return selected
        launcher = selected
    args = daemon_command(launcher, data, ports)
    env = runtime_environment(bundle) if launcher.parent != bundle else os.environ
    if os.name == "nt":
        return subprocess.call(args, env=env)
    os.execve(str(launcher), args, env)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (ValueError, OSError, KeyError, subprocess.SubprocessError) as error:
        sys.exit(f"CATH node: {error}")
