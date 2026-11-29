#!/usr/bin/env python3
"""Install compatible signed daemon releases one replica at a time."""
import argparse
import fcntl
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from node import check, daemon_command, free_local_ports, request_stop, rpc, stop_candidate, wait_for_node
from updates import NodeUpdates, digest

BASELINE = "41ee3a055ad82c3fbe2b9ef1afed5ba44ea4b986e4a33e9a526a5b8e774eface"


def durable_replace(source, target):
    os.replace(source, target)
    for directory in {source.parent, target.parent}:
        fd = os.open(directory, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(fd)
        finally:
            os.close(fd)


class Replicas:
    def __init__(self, base, ports):
        self.base = base
        self.ports = dict(zip(("a", "b"), ports))
        self.live = base / "bin/cathd"
        self.env = dict(os.environ, LD_LIBRARY_PATH=str(base / "lib"))
        self.updates = NodeUpdates(base / ".node-updates", self.env)
        self.directory = self.updates.directory
        self.journal = self.directory / "pending.json"
        self.previous = self.directory / "rollback-daemon"
        self.prepared = self.directory / "prepared-daemon"
        self.rejected = self.directory / "rejected-serial"

    def process(self, slot):
        parent = int((self.base / "nodes.lock").read_text())
        group = Path(f"/proc/{parent}")
        parent_args = (group / "cmdline").read_bytes().split(b"\0")
        if os.fsencode(self.base / "mainnet_nodes.py") not in parent_args:
            raise ValueError("Unexpected CATH supervisor")
        children = (group / f"task/{parent}/children").read_text().split()
        paths = []
        for pid in children:
            child = Path("/proc") / pid
            try:
                args = (child / "cmdline").read_bytes().split(b"\0")
            except FileNotFoundError:
                continue
            if args[0] == os.fsencode(self.live) and os.fsencode(self.base / f"chain-{slot}") in args:
                paths.append(child)
        if len(paths) > 1:
            raise ValueError(f"Expected at most one running CATH replica {slot}")
        return paths[0] if paths else None

    def block(self, slot, height):
        return rpc(self.ports[slot], "get_block_header_by_height", {"height": height})["block_header"]["hash"]

    def checkpoint(self):
        common = max(0, min(check(port)["height"] for port in self.ports.values()) - 9)
        block = self.block("a", common)
        if self.block("b", common) != block:
            raise ValueError("CATH replicas disagree at the upgrade checkpoint")
        return common, block

    def wait(self, slot, expected, checkpoint):
        timeout = time.monotonic() + 75
        while time.monotonic() < timeout:
            try:
                path = self.process(slot)
                if (path is not None and digest(path / "exe") == expected and check(self.ports[slot])["height"] >= checkpoint[0]
                        and self.block(slot, checkpoint[0]) == checkpoint[1]):
                    return
            except (OSError, ValueError, KeyError):
                pass
            time.sleep(2)
        raise RuntimeError(f"CATH replica {slot} did not recover with the expected release")

    def restart(self, slot, expected, checkpoint):
        path = self.process(slot)
        if path is not None and digest(path / "exe") != expected:
            request_stop(self.ports[slot])
        self.wait(slot, expected, checkpoint)

    def clear_journal(self):
        self.journal.unlink(missing_ok=True)
        self.previous.unlink(missing_ok=True)
        self.prepared.unlink(missing_ok=True)

    def recover(self):
        if not self.journal.exists():
            return
        saved = json.loads(self.journal.read_text())
        serial, _ = self.updates.current()
        if serial == saved["revision"] and digest(self.live) == saved["candidate"]:
            self.clear_journal()
            return
        expected = saved["previous"]
        if digest(self.previous) != expected:
            raise RuntimeError("CATH rollback executable failed its checksum")
        self.prepared.unlink(missing_ok=True)
        os.link(self.previous, self.prepared)
        durable_replace(self.prepared, self.live)
        for slot in reversed(tuple(self.ports)):
            self.restart(slot, expected, saved["checkpoint"])
        self.clear_journal()

    def apply(self):
        self.recover()
        revision, active = self.updates.current()
        expected = digest(active) if active else BASELINE
        if digest(self.live) != expected:
            raise RuntimeError("Installed CATH daemon differs from the expected release")
        rejected = int(self.rejected.read_text()) if self.rejected.exists() else 0
        release = self.updates.check(max(1, revision, rejected))
        if release is None:
            print(f"CATH node releases checked, serial {max(1, revision)} is current.")
            return
        revision, candidate, checksum = release
        with tempfile.TemporaryDirectory(dir=self.directory, prefix="preflight-") as tmp:
            ports = free_local_ports()
            process = subprocess.Popen(daemon_command(candidate, Path(tmp), ports), env=self.env,
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                wait_for_node(process, ports[1])
            finally:
                stop_candidate(process, ports[1])
        checkpoint = self.checkpoint()
        for slot in self.ports:
            process = self.process(slot)
            if process is None or digest(process / "exe") != expected:
                raise ValueError(f"CATH replica {slot} is running an unexpected executable")
        self.previous.unlink(missing_ok=True)
        self.prepared.unlink(missing_ok=True)
        os.link(self.live, self.previous)
        os.link(candidate, self.prepared)
        self.prepared.chmod(self.live.stat().st_mode & 0o777)
        with tempfile.NamedTemporaryFile(dir=self.directory, delete=False, mode="w") as file:
            path = Path(file.name)
            json.dump(dict(revision=revision, previous=expected, candidate=checksum, checkpoint=checkpoint), file)
            file.flush()
            os.fsync(file.fileno())
        durable_replace(path, self.journal)
        try:
            durable_replace(self.prepared, self.live)
            for slot in self.ports:
                self.restart(slot, checksum, checkpoint)
            self.updates.commit(revision, checksum)
        except BaseException:
            with tempfile.NamedTemporaryFile(dir=self.directory, delete=False, mode="w") as file:
                path = Path(file.name)
                file.write(str(revision) + "\n")
                file.flush()
                os.fsync(file.fileno())
            durable_replace(path, self.rejected)
            self.recover()
            raise
        self.clear_journal()
        print(f"CATH release {revision} verified on both replicas.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, required=True)
    parser.add_argument("--rpc", type=int, nargs=2, default=(39471, 39474))
    opt = parser.parse_args()
    if len(set(opt.rpc)) != 2 or any(not 0 < port < 65536 for port in opt.rpc):
        parser.error("Choose two distinct RPC ports")
    base = opt.base.resolve(strict=True)
    os.umask(0o077)
    with (base / "updates.lock").open("a+") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        Replicas(base, opt.rpc).apply()


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.SubprocessError) as error:
        sys.exit(f"CATH two-node update deferred: {error}")
