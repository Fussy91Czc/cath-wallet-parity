"""Loopback CATH development pool for three independent mining ports."""
import argparse
import asyncio
from dataclasses import dataclass, replace
from datetime import datetime, timezone
import itertools
import json
from pathlib import Path
import re
import time

from compact import compact
from devnet import calendar_options
from htp import ALGORITHMS, CLASSIC_ALGORITHMS, ROUND_TIMEOUT, Candidate, InvalidRound, RoundModel, genesis
from node import LocalNode, encode
from pow import RANDOMX_NONCE_BYTES, RANDOMX_NONCE_OFFSET, ProofOfWork, RandomX, classic_version, coinbase_parts, header
from pool_status import PoolStatus, write_status

HOST = "127.0.0.1"
PORTS = (3333, 3334, 3335)
BASE_TIME = int(datetime(2026, 11, 26, 0, 0, tzinfo=timezone.utc).timestamp())
DIFF1 = {"sha256d": 0xFFFF << 208, "scrypt": 0xFFFF << 224}
MAX_LINE = 16_384


def word_swap(data: bytes) -> bytes:
    return b"".join(data[offset:offset + 4][::-1] for offset in range(0, len(data), 4))


def notify(job_id: str, template: Candidate, target: int) -> list:
    prefix, suffix = coinbase_parts(template)
    previous = word_swap(bytes.fromhex(template.parent)[::-1])
    return [job_id, previous.hex(), prefix.hex(), suffix.hex(), [],
            f"{classic_version(template):08x}", f"{compact(target):08x}",
            f"{template.timestamp & 0xFFFFFFFF:08x}", True]


def hex_field(value: object, digits: int) -> str:
    if not isinstance(value, str) or not re.fullmatch(f"[0-9a-fA-F]{{{digits}}}", value):
        raise ShareError(20, "malformed hex field")
    return value.lower()


class ShareError(ValueError):
    def __init__(self, code: int, text: str):
        super().__init__(text)
        self.code = code


@dataclass(frozen=True)
class Job:
    id: str
    template: Candidate
    target: int


@dataclass(eq=False)
class Session:
    algorithm: str
    writer: asyncio.StreamWriter
    extra_nonce: str
    subscribed: bool = False
    worker: str | None = None
    job: Job | None = None
    xmrig: bool = False


class Pool:
    def __init__(self, node: LocalNode, proof: ProofOfWork, clock=None):
        self.node = node
        self.proof = proof
        self.clock = clock or (lambda: int(time.time()))
        self.sequence = itertools.count(1)
        self.sessions: set[Session] = set()
        self.pending: dict[str, Candidate] = {}
        self.submitted: set[str] = set()
        self.metrics = {name: {"accepted": 0, "rejected": 0, "blocks": 0} for name in ALGORITHMS}
        self.telemetry = PoolStatus()
        self.phase = None
        self.stamp = 0

    def send(self, session: Session, message: dict) -> None:
        session.writer.write(json.dumps(message, separators=(",", ":")).encode("ascii") + b"\n")

    def make_job(self, session: Session) -> Job:
        parent = self.node.best.round_id
        inputs = (f"pool-{parent}-{session.algorithm}",)
        if session.algorithm == "randomx":
            inputs += (f"randomx-work-{parent}-{session.extra_nonce}",)
        template, target = self.node.job(parent, session.algorithm, self.stamp, inputs)
        session.job = Job(f"{next(self.sequence):x}", template, target)
        return session.job

    def randomx_seed(self) -> str:
        return self.node.best.chain_id

    def xmrig_job(self, job: Job) -> dict:
        upper_limit = min((job.target + 1) >> 192, (1 << 64) - 1)
        return {"job_id": job.id, "algo": "rx/0", "blob": header(job.template, job.target).hex(),
                "target": upper_limit.to_bytes(8, "little").hex(), "height": self.node.best.block_count + 1,
                "seed_hash": self.randomx_seed()}

    def send_job(self, session: Session) -> None:
        job = self.make_job(session)
        if session.algorithm in CLASSIC_ALGORITHMS:
            self.send(session, {"id": None, "method": "mining.set_difficulty",
                                "params": [DIFF1[session.algorithm] / job.target]})
            self.send(session, {"id": None, "method": "mining.notify",
                                "params": notify(job.id, job.template, job.target)})
        elif session.xmrig:
            self.send(session, {"jsonrpc": "2.0", "method": "job", "params": self.xmrig_job(job)})

    def refresh(self) -> None:
        parent = self.node.best
        now = self.clock()
        late = now >= parent.closed_at + ROUND_TIMEOUT
        phase = (parent.round_id, late)
        if self.phase == phase:
            return
        self.phase = phase
        self.stamp = max(now, parent.closed_at + 1)
        self.pending.clear()
        self.submitted.clear()
        for session in tuple(self.sessions):
            if session.worker is not None and not session.writer.is_closing():
                self.send_job(session)

    def require_job(self, session: Session, job_id: object) -> Job:
        if session.worker is None:
            raise ShareError(24, "worker is not authorized")
        if session.job is None or session.job.id != job_id:
            raise ShareError(21, "stale or unknown job")
        return session.job

    def check_share(self, session: Session, job: Job, candidate: Candidate,
                    claimed_hash: str | None = None) -> bool:
        ident = candidate.work_id
        if ident in self.submitted:
            raise ShareError(22, "duplicate share")
        proof = self.proof(candidate, job.target)
        if claimed_hash is not None and proof.to_bytes(32, "little").hex() != claimed_hash:
            raise ShareError(23, "submitted RandomX hash does not match")
        if proof > job.target:
            raise ShareError(23, "proof below required difficulty")
        if candidate.algorithm in self.pending:
            raise ShareError(21, "this lane already has a candidate")
        self.submitted.add(ident)
        self.pending[candidate.algorithm] = candidate
        if len(self.pending) == 3 or (self.phase[1] and len(self.pending) == 2):
            try:
                _, accepted = self.node.submit(encode(tuple(self.pending.values())), self.clock())
            except InvalidRound as error:
                self.submitted.remove(ident)
                del self.pending[candidate.algorithm]
                raise ShareError(20, "node rejected the round") from error
            for block in accepted:
                self.metrics[block.candidate.algorithm]["blocks"] += 1
        self.metrics[session.algorithm]["accepted"] += 1
        self.telemetry.record(session.algorithm, self.clock(), job.target)
        return True

    def rpc_xmrig(self, session: Session, method: str, params: dict) -> dict:
        if method == "login":
            worker = params.get("login")
            if not isinstance(worker, str) or not 1 <= len(worker) <= 128:
                raise ShareError(24, "invalid worker")
            if session.worker is not None:
                raise ShareError(24, "session already authorized")
            offered = params.get("algo")
            if offered is not None and (not isinstance(offered, list) or "rx/0" not in offered):
                raise ShareError(23, "the RandomX port requires rx/0")
            session.worker = worker
            session.xmrig = True
            return {"id": session.extra_nonce, "status": "OK", "job": self.xmrig_job(self.make_job(session))}
        if not session.xmrig or params.get("id") != session.extra_nonce:
            raise ShareError(24, "unknown RandomX session")
        if method == "keepalived":
            return {"status": "KEEPALIVED"}
        if method == "submit":
            job = self.require_job(session, params.get("job_id"))
            nonce = int.from_bytes(bytes.fromhex(hex_field(params.get("nonce"), 8)), "little")
            claimed = hex_field(params.get("result"), 64)
            self.check_share(session, job, replace(job.template, nonce=nonce), claimed)
            return {"status": "OK"}
        raise ShareError(20, "unknown method")

    def rpc(self, session: Session, method: str, params: list) -> object:
        if session.algorithm in CLASSIC_ALGORITHMS:
            if method == "mining.configure":
                names = params[0] if params and isinstance(params[0], list) else []
                return {name: False for name in names if isinstance(name, str)}
            if method == "mining.extranonce.subscribe":
                return True
            if method == "mining.subscribe":
                session.subscribed = True
                return [[["mining.set_difficulty", session.extra_nonce],
                         ["mining.notify", session.extra_nonce]], session.extra_nonce, 4]
            if method == "mining.authorize":
                if not session.subscribed or not params or not isinstance(params[0], str) or not 1 <= len(params[0]) <= 128:
                    raise ShareError(24, "invalid worker")
                session.worker = params[0]
                return True
            if method == "mining.submit":
                if len(params) != 5 or params[0] != session.worker:
                    raise ShareError(24, "invalid worker or submit payload")
                job = self.require_job(session, params[1])
                extra = session.extra_nonce + hex_field(params[2], 8)
                if int(hex_field(params[3], 8), 16) != (job.template.timestamp & 0xFFFFFFFF):
                    raise ShareError(21, "ntime rolling is disabled in this development pool")
                candidate = replace(job.template, extra_nonce=extra, nonce=int(hex_field(params[4], 8), 16))
                return self.check_share(session, job, candidate)
        else:
            if method == "cath.job":
                if session.xmrig:
                    raise ShareError(20, "session uses the XMRig protocol")
                session.worker = "randomx-dev"
                if session.job is None:
                    self.send_job(session)
                job = session.job
                return {"job_id": job.id, "blob": header(job.template, job.target).hex(),
                        "nonce_offset": RANDOMX_NONCE_OFFSET, "nonce_bytes": RANDOMX_NONCE_BYTES,
                        "target": f"{job.target:064x}", "seed": self.randomx_seed()}
            if method == "cath.submit":
                if session.xmrig or len(params) != 2:
                    raise ShareError(20, "invalid RandomX submit payload")
                job = self.require_job(session, params[0])
                return self.check_share(session, job, replace(job.template, nonce=int(hex_field(params[1], 8), 16)))
        raise ShareError(20, "unknown method")

    async def handle(self, algorithm: str, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        session = Session(algorithm, writer, f"{next(self.sequence):08x}")
        self.sessions.add(session)
        try:
            while line := await asyncio.wait_for(reader.readline(), timeout=240):
                request = json.loads(line)
                if not isinstance(request, dict) or not isinstance(request.get("method"), str):
                    raise ValueError("invalid request")
                method = request["method"]
                params = request.get("params", [])
                xmrig_protocol = algorithm == "randomx" and method in ("login", "submit", "keepalived")
                self.refresh()
                reply = {"id": request.get("id"), "result": None, "error": None}
                if xmrig_protocol:
                    reply["jsonrpc"] = "2.0"
                try:
                    expected = dict if xmrig_protocol else list
                    if not isinstance(params, expected):
                        raise ShareError(20, "invalid params")
                    operation = self.rpc_xmrig if xmrig_protocol else self.rpc
                    reply["result"] = operation(session, method, params)
                except ShareError as error:
                    if method in ("mining.submit", "cath.submit", "submit"):
                        self.metrics[algorithm]["rejected"] += 1
                    if method == "mining.submit":
                        reply["result"] = False
                    reply["error"] = ({"code": error.code, "message": str(error)} if xmrig_protocol
                                      else [error.code, str(error), None])
                self.send(session, reply)
                if method == "mining.authorize" and reply["result"]:
                    self.send_job(session)
                self.refresh()
                await writer.drain()
        except (ValueError, RecursionError, OSError, asyncio.TimeoutError):
            pass
        finally:
            self.sessions.discard(session)
            writer.close()
            try:
                await writer.wait_closed()
            except OSError:
                pass

    def status_snapshot(self, ports: dict[str, int], status: str = "online") -> dict:
        workers = {name: set() for name in ALGORITHMS}
        for session in self.sessions:
            if session.worker is not None and not session.writer.is_closing():
                workers[session.algorithm].add(session.worker)
        blocks = {name: self.metrics[name]["blocks"] for name in ALGORITHMS}
        return self.telemetry.snapshot(self.clock(), ports, workers, blocks, status=status)

    async def tick(self, ports: dict[str, int], path: Path | None) -> None:
        counter = 0
        while True:
            self.refresh()
            if path is not None and counter % 5 == 0:
                write_status(path, self.status_snapshot(ports))
            counter += 1
            await asyncio.sleep(1)

    async def start(self, ports: tuple[int, int, int]) -> tuple[asyncio.AbstractServer, ...]:
        servers = []
        try:
            for name, port in zip(ALGORITHMS, ports, strict=True):
                async def connect(reader, writer, algorithm=name):
                    await self.handle(algorithm, reader, writer)
                servers.append(await asyncio.start_server(connect, HOST, port, limit=MAX_LINE))
            return tuple(servers)
        except BaseException:
            for server in servers:
                server.close()
                await server.wait_closed()
            raise


async def serve(args) -> None:
    parameters = args.parameters
    chain_id = genesis(parameters, BASE_TIME).chain_id
    with RandomX(args.randomx_lib, bytes.fromhex(chain_id)) as rx:
        proof = ProofOfWork(rx)
        with LocalNode(RoundModel(parameters, BASE_TIME, proof), args.db) as node:
            pool = Pool(node, proof)
            servers = await pool.start(tuple(args.ports))
            ports = {name: server.sockets[0].getsockname()[1] for name, server in zip(ALGORITHMS, servers)}
            print(json.dumps({"host": HOST, "ports": ports}), flush=True)
            try:
                await pool.tick(ports, args.status_json)
            finally:
                for server in servers:
                    server.close()
                    await server.wait_closed()
                if args.status_json is not None:
                    write_status(args.status_json, pool.status_snapshot(ports, "maintenance"))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--db", type=Path, required=True)
    parser.add_argument("--randomx-lib", type=Path, required=True)
    parser.add_argument("--ports", type=int, nargs=3, default=PORTS)
    parser.add_argument("--status-json", type=Path, help="write an atomic pool status snapshot every five seconds")
    calendar_options(parser)
    args = parser.parse_args()
    if any(not 0 <= port <= 65535 for port in args.ports):
        parser.error("each port must be in 0..65535")
    asyncio.run(serve(args))


if __name__ == "__main__":
    main()
