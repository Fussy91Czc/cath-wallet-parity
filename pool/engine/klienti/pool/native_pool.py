"""Run the local LAJKTO CATH Stratum ports against the native HTP regtest."""
import argparse
import asyncio
from dataclasses import dataclass
import json
from pathlib import Path
import re
import sys
import time

from cath_networks import NETWORKS
from htp import ALGORITHMS, Candidate
from pool import HOST, PORTS, Job, Pool, ShareError
from pool_status import write_status
from pow import ProofOfWork, RandomX, header
from sync_cath import HASH, SyncError, Tip, genesis, node_tip, port_number, rpc

HEX = re.compile(r"(?:[0-9a-f]{2})+")


@dataclass(frozen=True)
class Commitment:
    digest: str

    def commitment(self):
        return self.digest


@dataclass(frozen=True)
class Member:
    height: int
    template_blob: str
    commitment: str
    target: int
    timestamp: int | None = None


@dataclass(frozen=True)
class MiningPlan:
    anchor: str
    timestamp: int
    members: dict[str, Member]
    independent_lane_timing: bool = False


class NativePool(Pool):
    def __init__(self, daemon_port, addresses, mask, proof, seed, network=NETWORKS["regtest"]):
        super().__init__(None, proof)
        self.daemon_port = daemon_port
        self.addresses = addresses
        self.mask = mask
        self.seed = seed
        self.network = network
        self.lanes = tuple(lane for lane in range(3) if mask & (1 << lane))
        self.plan = None
        self.refresh_after = 0.0
        self.last_error = None
        self.tx_count = None
        self.latest_blocks = {}
        self.rounds = 0
        self.next_lane_refresh = 0.0

    def randomx_seed(self):
        return self.seed

    def read_plan(self, tip, mana_receipts=()):
        result = rpc(self.daemon_port, "get_cath_mining_job",
                     {"lane_mask": self.mask, "addresses": self.addresses, **({"mana_receipts": list(mana_receipts)} if mana_receipts else {})}, timeout=6)
        anchor, stamp = result.get("anchor"), result.get("timestamp")
        if anchor != tip.block_hash or result.get("seed_hash") != self.seed or type(stamp) is not int:
            raise SyncError("The native job does not match the observed daemon tip")
        wire_members = result.get("members")
        if not isinstance(wire_members, list) or len(wire_members) != len(self.lanes):
            raise SyncError("The daemon returned an incomplete mining plan")
        members = {}
        for offset, (lane, item) in enumerate(zip(self.lanes, wire_members, strict=True)):
            height, blob, commitment, target = (item[key] for key in ("height", "template_blob", "commitment", "target"))
            if (item.get("lane") != lane or height != tip.height + offset or not HEX.fullmatch(blob)
                    or not HASH.fullmatch(commitment) or not HASH.fullmatch(target) or int(target, 16) == 0):
                raise SyncError("Invalid native mining member")
            members[ALGORITHMS[lane]] = Member(height, blob, commitment, int(target, 16), stamp)
        return MiningPlan(anchor, stamp, members, result.get("independent_lane_timing") is True)

    def completed_lanes(self):
        return set(self.pending)

    def fresh_lane_plan(self, tip):
        return self.read_plan(tip)

    def persist_lane_plan(self, plan):
        pass

    def refresh_lane_jobs(self, tip):
        old = self.plan
        now = time.monotonic()
        if old is None or not old.independent_lane_timing or now < self.next_lane_refresh:
            return
        self.next_lane_refresh = now + 10.0
        solved = self.completed_lanes()
        if solved.issuperset(old.members):
            return
        try:
            fresh = self.fresh_lane_plan(tip)
            if (not fresh.independent_lane_timing or fresh.anchor != old.anchor or
                fresh.members.keys() != old.members.keys() or
                any(fresh.members[k].target != old.members[k].target for k in old.members)):
                raise SyncError("Lane rotation does not match the fixed round target")
            members = {k: old.members[k] if k in solved else fresh.members[k] for k in old.members}
            plan = MiningPlan(old.anchor, old.timestamp, members, True)
            self.persist_lane_plan(plan)
            self.plan = plan
        except (OSError, SyncError, RuntimeError, ValueError, TypeError, KeyError) as error:
            self.last_error = str(error)
            return
        for session in tuple(self.sessions):
            if session.algorithm not in solved and session.worker is not None and not session.writer.is_closing():
                self.send_job(session)

    def invalidate(self):
        self.plan = None
        self.pending.clear()
        self.submitted.clear()
        for session in tuple(self.sessions):
            session.job = None

    def refresh(self, force=False):
        now = time.monotonic()
        if not force and now < self.refresh_after:
            return
        self.refresh_after = now + 0.5
        try:
            info = rpc(self.daemon_port, "get_info", timeout=6)
            height, block_hash, tx_count = (info[key] for key in ("height", "top_block_hash", "tx_pool_size"))
            if not self.network.matches_node(info) or type(height) is not int or not HASH.fullmatch(block_hash):
                raise SyncError("The mining source is not on the configured CATH network")
            tip = Tip(height, block_hash)
            if self.plan is not None and self.plan.anchor == tip.block_hash and (
                    self.completed_lanes() or self.tx_count == tx_count):
                self.refresh_lane_jobs(tip)
                return
            self.invalidate()
            self.plan = self.read_plan(tip)
            self.next_lane_refresh = time.monotonic() + 10.0
            self.tx_count = tx_count
            self.last_error = None
        except (OSError, SyncError, ValueError, TypeError, KeyError) as error:
            self.invalidate()
            self.last_error = str(error)
            return
        for session in tuple(self.sessions):
            if session.worker is not None and not session.writer.is_closing():
                self.send_job(session)

    def make_job(self, session):
        if self.plan is None or session.algorithm not in self.plan.members:
            raise ShareError(21, "no native job for this algorithm")
        member = self.plan.members[session.algorithm]
        template = Candidate(session.algorithm, self.plan.anchor, member.timestamp if member.timestamp is not None else self.plan.timestamp, 0,
                             payment=Commitment(member.commitment))
        session.job = Job(f"{next(self.sequence):x}", template, member.target)
        return session.job

    def send_job(self, session):
        if self.plan is not None and session.algorithm in self.plan.members:
            super().send_job(session)

    def rpc_xmrig(self, session, method, params):
        if method == "login" and (self.plan is None or "randomx" not in self.plan.members):
            raise ShareError(21, "no native RandomX job")
        return super().rpc_xmrig(session, method, params)

    def rpc(self, session, method, params):
        if method == "cath.job" and (self.plan is None or "randomx" not in self.plan.members):
            raise ShareError(21, "no native RandomX job")
        return super().rpc(session, method, params)

    def xmrig_job(self, job):
        upper = min((job.target + 1) >> 192, (1 << 64) - 1)
        return {"job_id": job.id, "algo": "rx/0", "blob": header(job.template, job.target).hex(),
                "target": upper.to_bytes(8, "little").hex(), "seed_hash": self.seed,
                "height": self.plan.members["randomx"].height}

    def check_share(self, session, job, candidate, claimed_hash=None):
        plan = self.plan
        if plan is None or candidate.parent != plan.anchor:
            raise ShareError(21, "stale native tip")
        ident = candidate.work_id
        if ident in self.submitted:
            raise ShareError(22, "duplicate share")
        if candidate.algorithm in self.pending:
            raise ShareError(21, "this algorithm already has a solution")
        proof = self.proof(candidate, job.target)
        if claimed_hash is not None and proof.to_bytes(32, "little").hex() != claimed_hash:
            raise ShareError(23, "submitted RandomX hash does not match")
        if proof > job.target:
            raise ShareError(23, "proof below native difficulty")

        self.pending[candidate.algorithm] = candidate
        self.submitted.add(ident)
        if len(self.pending) == len(plan.members):
            try:
                result = rpc(self.daemon_port, "submit_cath_mining_round",
                             {"lane_mask": self.mask,
                              "templates": [member.template_blob for member in plan.members.values()],
                              "proofs": [{"nonce": self.pending[name].nonce,
                                          "extra_nonce": self.pending[name].extra_nonce}
                                         for name in plan.members]}, timeout=20)
                blocks = result.get("blocks")
                if (not isinstance(blocks, list) or len(blocks) != len(plan.members)
                        or any(not isinstance(value, str) or not HASH.fullmatch(value) for value in blocks)
                        or result.get("height") != max(member.height for member in plan.members.values())):
                    raise SyncError("Native node did not acknowledge a complete round")
            except (OSError, SyncError, ValueError) as error:
                self.invalidate()
                self.refresh_after = 0.0
                raise ShareError(20, "native node did not confirm the submitted round") from error
            self.latest_blocks = dict(zip(plan.members, blocks, strict=True))
            self.rounds += 1
            for name in plan.members:
                self.metrics[name]["blocks"] += 1
            self.invalidate()
            self.refresh_after = 0.0
        self.metrics[session.algorithm]["accepted"] += 1
        self.telemetry.record(session.algorithm, self.clock(), job.target)
        return True

    def status_snapshot(self, ports, status="prelaunch"):
        snapshot = super().status_snapshot(ports, status)
        snapshot["mode"] = "native-" + self.network.name
        snapshot["genesis"] = self.seed
        snapshot["rounds"] = self.rounds
        snapshot["latest_native_blocks"] = self.latest_blocks
        snapshot["daemon_ready"] = self.plan is not None
        snapshot["template_anchor"] = self.plan.anchor if self.plan else None
        snapshot["template_source_pool_size"] = self.tx_count if self.plan else None
        return snapshot

    async def tick(self, ports, path):
        while True:
            self.refresh()
            if path is not None:
                write_status(path, self.status_snapshot(ports))
            await asyncio.sleep(1)


async def serve(args):
    seed = genesis(args.daemon_port)
    node_tip(args.daemon_port)
    with RandomX(args.randomx_lib, bytes.fromhex(seed)) as rx:
        pool = NativePool(args.daemon_port, args.addresses, args.lane_mask, ProofOfWork(rx), seed)
        pool.refresh(force=True)
        servers = await pool.start(tuple(args.ports))
        ports = {name: server.sockets[0].getsockname()[1]
                 for name, server in zip(ALGORITHMS, servers, strict=True)}
        print(json.dumps({"host": HOST, "ports": ports, "mode": "native-regtest"}), flush=True)
        try:
            await pool.tick(ports, args.status_json)
        finally:
            for server in servers:
                server.close()
                await server.wait_closed()
            if args.status_json is not None:
                write_status(args.status_json, pool.status_snapshot(ports, "maintenance"))


def listen_port(raw):
    return 0 if raw == "0" else port_number(raw)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--daemon-port", type=port_number, required=True)
    cli.add_argument("--addresses", nargs=3, required=True, metavar=("SHA256D", "SCRYPT", "RANDOMX"))
    cli.add_argument("--ports", nargs=3, type=listen_port, default=PORTS)
    cli.add_argument("--lane-mask", type=int, choices=(3, 5, 6, 7), default=7)
    cli.add_argument("--randomx-lib", type=Path, required=True)
    cli.add_argument("--status-json", type=Path)
    args = cli.parse_args()
    try:
        asyncio.run(serve(args))
    except KeyboardInterrupt:
        return 0
    except (OSError, SyncError, ValueError) as error:
        print(f"CATH pool: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
