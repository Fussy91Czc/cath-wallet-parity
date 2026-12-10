"""Serve the three CATH development Stratum lanes and account for individual native addresses."""
import argparse
import asyncio
from contextlib import nullcontext
from dataclasses import asdict, dataclass, replace
from functools import lru_cache
import json
from http.client import HTTPException
import os
from pathlib import Path
import re
import secrets
import struct
import sys
from tempfile import NamedTemporaryFile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from accounting import Accounting, settle
from epiphany import confirmed_epiphany
from cath_networks import NETWORKS
from cath_peer import GENESIS
from htp import ALGORITHMS, CLASSIC_ALGORITHMS
from timeout_rounds import TimeoutRounds, PAIRS, POOL_TIMEOUT_SECONDS, lanes
from mana import DAY, Gate, Parish
from native_pool import NativePool, MiningPlan, Member
from receipts import ManaJob, Receipts, bind_job, receipt_matches_address
from pool import DIFF1, MAX_LINE, Job, ShareError, notify
from pow import ProofOfWork, RandomX
from private_wallet import wallet_session
from sync_cath import genesis, rpc, SyncError

PORTS = (43333, 43334, 43335)
CLASSIC_INFLIGHT_SECONDS = 10


def share_target(target):
    return min((1 << 256) - 1, (target + 1) * 4 - 1)


@dataclass(frozen=True)
class SharedPoolJob(Job):
    share_limit: int
    mask: int = 7
    member: Member | None = None


@dataclass(frozen=True)
class SharedManaJob(ManaJob):
    pool_share_limit: int
    mask: int = 7
    member: Member | None = None


# Expected work per share. Separate state for each authenticated mining session.
# Keep the ordinary share target at least as easy as the consensus block target.
SHARE_WORK = {
    "sha256d": (1 << 24, 1 << 20),
    "scrypt": (1 << 17, 1 << 10),
    "randomx": (1 << 13, 1 << 7),
}


@dataclass
class SharedDifficulty:
    work: int
    minimum: int
    started: float | None = None
    samples: int = 0
    sample_work: int = 0

    def limit(self, native_target, now):
        if self.started is None:
            self.started = now
        elapsed = now - self.started
        if elapsed >= 60 or self.samples >= 8:
            if self.samples:
                desired = int(self.sample_work * 15 / max(elapsed, 0.25))
                self.work = max(self.minimum, min(1 << 48,
                                max(self.work // 2, min(self.work * 16, desired))))
            else:
                self.work = max(self.minimum, self.work // 2)
            self.started, self.samples, self.sample_work = now, 0, 0
        return max(native_target, (1 << 256) // self.work - 1)

    def accepted(self, assigned_target):
        self.samples += 1
        self.sample_work += (1 << 256) // (assigned_target + 1)


def assigned_share_target(job):
    if isinstance(job, SharedManaJob):
        return job.pool_share_limit
    if isinstance(job, (ManaJob, SharedPoolJob)):
        return job.share_limit
    return share_target(job.target)


def varint(number):
    if number < 128: return bytes([number])
    return bytes([(number & 127) | 128]) + varint(number >> 7)


def member_matches(row, anchor, member, lane, proof, stamp, mask=7):
    block = json.loads(row["json"])
    extra = block["miner_tx"]["extra"]
    extra = bytes.fromhex(extra) if isinstance(extra,str) else bytes(extra)
    witness = b"CHTP\x02" + bytes([mask, lane]) + struct.pack("<QI",stamp,proof["nonce"]) + bytes.fromhex(proof["extra_nonce"])
    suffix = bytes([2,len(witness)]) + witness
    if not extra.endswith(suffix): return False
    full = varint(len(extra)) + extra
    block_blob = bytes.fromhex(row["blob"])
    if block_blob.count(full) != 1: return False
    base = extra[:-len(suffix)]
    restored = block_blob.replace(full,varint(len(base))+base,1)
    # A new HTP round stores its closure time in all native headers, while
    # each winning proof keeps the exact template timestamp in its witness.
    pos=0
    for _ in range(2):
        while restored[pos] & 128: pos += 1
        pos += 1
    stamp_pos=pos
    while restored[pos] & 128: pos += 1
    pos += 1
    return (restored[:stamp_pos] + varint(stamp) + bytes.fromhex(anchor)
            + restored[pos+32:]) == bytes.fromhex(member["template_blob"])


def save_web(path, data):
    with NamedTemporaryFile("w",dir=path.parent,prefix=".cath-feed-",delete=False) as stream:
        temp=Path(stream.name)
        try:
            json.dump(data,stream,separators=(",",":"),allow_nan=False)
            stream.flush()
            os.fchmod(stream.fileno(),0o644)
        except BaseException:
            temp.unlink(missing_ok=True); raise
    try: os.replace(temp,path)
    finally: temp.unlink(missing_ok=True)


class PublicPool(NativePool):
    def __init__(self, port, address, proof, book, wallet, parish_book=None, mana_units=None, seed=GENESIS, gate_threshold=None, network=NETWORKS["regtest"], commission=None):
        super().__init__(port,[address]*3,7,proof,seed,network)
        self.book,self.wallet=book,wallet
        self.timeout=TimeoutRounds(book.db)
        self.commission=commission
        self.parish_book=parish_book or book
        self.parish = Parish(self.parish_book.db)
        self.receipts=Receipts(book.db)
        self.mana_units=mana_units
        self.gate_threshold=gate_threshold
        self.mana_salt=lambda:secrets.randbits(64)
        self.budgets={}
        self.receipt_capable=False
        self.gate = None
        self.holiday_event = None
        self.cached_address=lru_cache(maxsize=1024)(self.is_native_address)
        self._proof_submission=None
        self._proof_retry_anchor=None
        self._proof_retry_after=0.0
        self._proof_failed_mask=None
        self._proof_started_at=0.0
        self._proof_metrics={"attempts":0,"acks":0,"failures":0,"retries":0,"completion_ms_total":0.0,"last_completion_ms":None,"last_error_type":None,"closing_stale":0}

    def is_native_address(self, value):
        if not re.fullmatch(r"[1-9A-HJ-NP-Za-km-z]{95,106}",value): return False
        result=self.wallet.call("validate_address",address=value,any_net_type=False,allow_openalias=False)
        return result.get("valid") and not result.get("integrated")

    def auth(self,raw):
        if not isinstance(raw,str) or not self.cached_address(raw.split(".",1)[0]):
            raise ShareError(24,"V cestě ti stojí peklo. Použij nativní adresu CATH.")

    def select_mode(self,session,password):
        requested=isinstance(password,str) and password.strip().lower() in ("solo","mode=solo")
        if requested and self.commission is None:
            raise ShareError(24,"SOLO payouts are unavailable on this pool")
        if session.worker is not None and getattr(session,"solo",False)!=requested:
            raise ShareError(24,"Reconnect to change pool mode")
        session.solo=requested

    def subject(self, session):
        if getattr(session, "mana_authenticated", False):
            return "wallet/" + session.worker.split(".", 1)[0]
        if not hasattr(session, "mana_observer"):
            session.mana_observer = "session/" + secrets.token_hex(16)
        return session.mana_observer

    def feedback(self, session, now):
        address = session.worker.split(".", 1)[0]
        profile = self.parish.profile(self.subject(session), address, now // DAY)
        gate = self.gate
        if gate is None:
            eligibility = "gate_unavailable"
        elif not gate.open:
            eligibility = "gate_closed"
        elif profile["karma"] == "purgatory":
            eligibility = "karma_paused"
        elif not getattr(session, "mana_authenticated", False):
            eligibility = "wallet_signature_required"
        else:
            eligibility = "awaiting_native_verification"
        message=None
        notices=self.receipts.counts(address)
        if notices.get("confirmed"): message="Padl ti anděl."
        elif notices.get("pending") or notices.get("queued"): message="Čeká na potvrzení."
        return dict(**profile, message=message, confirmed_block=getattr(self,"confirmed_block",None), holiday_event=self.holiday_event, receipts=notices, budget=self.budgets,
                    scope="wallet" if getattr(session, "mana_authenticated", False) else "session",
                    eligibility=eligibility, issuance_active=bool(self.receipt_capable and eligibility=="awaiting_native_verification"))

    def rpc(self,session,method,params):
        if method=="mining.authorize":
            self.auth(params[0] if params else None)
            self.select_mode(session,params[1] if len(params)>1 else "")
        if method=="cath.mana_status":
            if not session.worker or params: raise ShareError(24,"Přihlas nejprve RandomX worker.")
            return self.feedback(session,int(time.time()))
        if method=="cath.mana_relay":
            if not getattr(session,"mana_authenticated",False) or len(params) not in (1,2) or not isinstance(params[0],str) or not re.fullmatch(r"[a-fA-F0-9]{328}",params[0]):
                raise ShareError(24,"V cestě ti stojí peklo.")
            address=params[1] if len(params)==2 else session.worker.split(".",1)[0]
            raw=params[0].lower()
            if not isinstance(address,str) or not self.cached_address(address) or not receipt_matches_address(raw,address):
                raise ShareError(24,"Adresa příjemce nesouhlasí s dokladem.")
            kind=self.wallet.call("validate_address",address=address,any_net_type=False,allow_openalias=False)
            if kind.get("subaddress"):
                raise ShareError(24,"Doklad vyžaduje primární adresu CATH.")
            permitted=self.parish.profile("wallet/"+address,address,int(time.time())//DAY)["karma"]!="purgatory"
            try:
                return self.receipts.relay(self.daemon_port,raw,address,permitted)
            except (OSError,SyncError) as exc:
                raise ShareError(23,"Uzel doklad nepřijal.") from exc
        if method in ("cath.mana_challenge", "cath.mana_auth"):
            if session.algorithm != "randomx" or not session.xmrig or not session.worker:
                raise ShareError(24,"V cestě ti stojí peklo. Přihlas nejprve RandomX worker.")
            address = session.worker.split(".", 1)[0]
            if method=="cath.mana_challenge" and not params:
                message = "CATH-MANA-POOL-LOGIN/1|" + self.seed + "|" + address + "|" + secrets.token_hex(32)
                session.mana_challenge = (message, time.monotonic() + 120)
                return {"message": message}
            challenge = getattr(session, "mana_challenge", None)
            session.mana_challenge = None
            if (method != "cath.mana_auth" or len(params) != 1 or not isinstance(params[0],str)
                    or len(params[0]) > 256 or not challenge or time.monotonic() > challenge[1]):
                raise ShareError(24,"V cestě ti stojí peklo. Podpis připojení vypršel.")
            result = self.wallet.call("verify", data=challenge[0], address=address, signature=params[0])
            if not result.get("good") or result.get("signature_type") != "spend":
                raise ShareError(24,"V cestě ti stojí peklo. Podpis připojení nesouhlasí.")
            session.mana_authenticated = True
            info=self.feedback(session,int(time.time()))
            if self.receipt_capable:
                info["job"]=self.xmrig_job(self.make_job(session))
            return info
        if method.startswith("cath."):
            raise ShareError(20,"Use native Stratum or XMRig login")
        try:
            return super().rpc(session,method,params)
        except ShareError as exc:
            if exc.code == 24:
                raise ShareError(24,"V cestě ti stojí peklo. " + str(exc)) from exc
            raise

    def rpc_xmrig(self,session,method,params):
        try:
            if method=="login":
                self.auth(params.get("login"))
                self.select_mode(session,params.get("pass",params.get("passwd","")))
            result = super().rpc_xmrig(session,method,params)
        except ShareError as exc:
            if exc.code == 24 and not str(exc).startswith("V cestě ti stojí peklo."):
                raise ShareError(24,"V cestě ti stojí peklo. " + str(exc)) from exc
            raise
        if method in ("login","submit","keepalived"):
            result["cath"] = self.feedback(session,int(time.time()))
        return result

    def read_plan(self,tip):
        self.gate = None
        self.receipt_capable=False
        self.budgets={}
        try:
            snapshot = rpc(self.daemon_port,"get_cath_mana_gate",timeout=6)
            gate = Gate.from_node(snapshot,tip.block_hash,self.gate_threshold)
            if self.network.name != "regtest":
                self.holiday_event = confirmed_epiphany(snapshot, tip)
            self.receipt_capable={'month_used','released','cycle_used','cycle_month'}.issubset(snapshot) and gate.height>=144
            if self.receipt_capable:
                self.budgets=dict(available_atoms=snapshot['released']-snapshot['cycle_used'],
                                  released_atoms=snapshot['released'], cycle_month=snapshot['cycle_month'],
                                  month_paid_atoms=snapshot['month_used'],
                                  cycle_left_atoms=100000000000000-snapshot['cycle_used'])
            def canonical(height):
                return rpc(self.daemon_port,"get_block_header_by_height",dict(height=height),timeout=6)["block_header"]["hash"]
            with self.parish_book.write():
                self.parish.transition(gate, canonical, int(time.time()) // DAY)
            self.gate = gate
        except (OSError, SyncError, ValueError, TypeError, KeyError):
            # Ordinary mining continues against a 0.7 node or an unavailable gate.
            pass
        row=self.book.db.execute("""SELECT plan FROM plans WHERE anchor=? AND EXISTS
               (SELECT 1 FROM shares WHERE anchor=?)""",(tip.block_hash,tip.block_hash)).fetchone()
        if row:
            old=json.loads(row[0])
            plan=MiningPlan(old["anchor"],old["timestamp"],{k:Member(**v) for k,v in old["members"].items()},old.get("independent_lane_timing") is True)
            if not plan.independent_lane_timing:
                # A cutover may occur with durable shares already in this old
                # anchor. Keep every template and winning proof, but promote
                # the existing plan if the native node now declares the epoch.
                try:
                    fresh=super().read_plan(tip)
                    if fresh.independent_lane_timing:
                        if (fresh.anchor!=plan.anchor or fresh.members.keys()!=plan.members.keys()
                                or any(fresh.members[k].target!=plan.members[k].target for k in plan.members)):
                            raise SyncError("Legacy plan targets do not match the activated native epoch")
                        plan=MiningPlan(plan.anchor,plan.timestamp,plan.members,True)
                        self.persist_lane_plan(plan)
                except (OSError,ValueError,TypeError,KeyError):
                    pass
            return plan
        claims=self.receipts.eligible(self.daemon_port,tip.height) if self.receipt_capable else []
        # A batch may touch the last available atom. Keep the longest valid prefix.
        while True:
            try:
                plan=super().read_plan(tip,claims)
                break
            except SyncError:
                if not claims: raise
                claims.pop()

        self.book.db.execute("INSERT OR REPLACE INTO plans VALUES(?,?,?)",(plan.anchor,tip.height,json.dumps(asdict(plan))))
        return plan

    def completed_lanes(self):
        if self.plan is None:
            return set()
        return set(self.proofs(self.plan.anchor))

    def fresh_lane_plan(self,tip,mask=7):
        claims=self.receipts.eligible(self.daemon_port,tip.height) if self.receipt_capable else []
        while True:
            try:
                return super().read_plan(tip,claims,mask)
            except SyncError:
                if not claims: raise
                claims.pop()

    def refresh_timeout_plan(self,tip):
        timing=self.timeout
        if self.plan is None or not self.plan.independent_lane_timing:
            return False
        now=time.monotonic()
        if now < timing.next_refresh: return False
        timing.next_refresh=now+10
        old,old_mask=timing.plan,timing.mask
        try:
            if timing.anchor!=tip.block_hash:
                parent=rpc(self.daemon_port,"get_block_header_by_hash",{"hash":tip.block_hash},timeout=5)["block_header"]
                if parent["hash"]!=tip.block_hash: raise SyncError("Timeout anchor changed")
                # Pool scheduling is separate from the historical consensus
                # minimum, which also participates in difficulty replay.
                timing.eligible_at=parent["timestamp"]+POOL_TIMEOUT_SECONDS
                timing.anchor=tip.block_hash
            stamp=int(time.time())
            if stamp < timing.eligible_at: return False
            mask=timing.select(self.plan,stamp)
            if mask==7:
                timing.mask,timing.plan=7,None
            else:
                fresh=self.fresh_lane_plan(tip,mask)
                if (not fresh.independent_lane_timing or fresh.timestamp<timing.eligible_at or
                        any(member.target!=self.plan.members[name].target for name,member in fresh.members.items())):
                    raise SyncError("Timeout job violates parent timing or lane target")
                timing.mask,timing.plan=mask,fresh
        except (OSError,SyncError,ValueError,KeyError,TypeError):
            # A transient template RPC failure must not throw away a validated
            # same-anchor pair and redirect its miners to a different mask.
            if (old is not None and old.anchor==tip.block_hash==self.plan.anchor
                    and old.independent_lane_timing and timing.eligible_at is not None
                    and old.timestamp>=timing.eligible_at
                    and all(member.target==self.plan.members[name].target
                            for name,member in old.members.items())):
                timing.mask,timing.plan=old_mask,old
                timing._selection_anchor,timing._selected_mask=old.anchor,old_mask
            else:
                timing.mask,timing.plan=7,None
                timing._selection_anchor,timing._selected_mask=None,None
        return old!=timing.plan

    def refresh_lane_jobs(self, tip):
        changed = self.refresh_timeout_plan(tip)
        super().refresh_lane_jobs(tip)
        # Native templates for solved lanes are frozen until the round closes.
        # Their per-session share targets still need to adapt during that wait.
        now = time.monotonic()
        if self.plan is None or now < getattr(self, "next_share_refresh", 0.0):
            return
        self.next_share_refresh = now + 10.0
        solved = self.completed_lanes()
        for session in tuple(self.sessions):
            difficulty = getattr(session, "shared_difficulty", None)
            if (session.algorithm not in solved or session.worker is None
                    or session.writer.is_closing() or difficulty is None
                    or difficulty.started is None):
                continue
            if changed or now - difficulty.started >= 60 or difficulty.samples >= 8:
                self.send_job(session)

    def persist_lane_plan(self,plan):
        # The winning proof transaction already freezes its lane. Only the
        # unproven member templates are replaced, retaining all accepted work.
        height=plan.members["sha256d"].height
        with self.book.write():
            result=self.book.db.execute("UPDATE plans SET plan=? WHERE anchor=? AND height=?",
                (json.dumps(asdict(plan)),plan.anchor,height))
            if result.rowcount!=1:
                raise RuntimeError("CATH independent lane plan lost its durable anchor")

    def invalidate(self):
        super().invalidate()
        self.timeout.reset()
        self.gate = None
        self.holiday_event = None

    def make_job(self,session):
        previous = session.job
        classic = session.algorithm in CLASSIC_ALGORITHMS
        source=(self.latest_lane_plan if classic else None) or self.plan
        mask=7
        pair=self.timeout.plan
        if pair and pair.anchor==self.plan.anchor and session.algorithm in pair.members:
            if session.algorithm not in self.timeout.solutions(pair.anchor,self.timeout.mask):
                source,mask=pair,self.timeout.mask
        job=super().make_job(session,source)
        member=source.members[session.algorithm]
        if (classic and previous is not None and previous.template == job.template
                and previous.target == job.target and getattr(previous,"mask",7)==mask):
            # Some Stratum miners compare the header and keep its original ID.
            # Change the share difficulty only when real new work is available.
            session.job = previous
            return previous
        if session.algorithm in SHARE_WORK:
            if not hasattr(session, "shared_difficulty"):
                session.shared_difficulty = SharedDifficulty(*SHARE_WORK[session.algorithm])
            limit = session.shared_difficulty.limit(job.target, time.monotonic())
            job = SharedPoolJob(job.id, job.template, job.target, limit, mask, member)
        if session.algorithm=='randomx' and self.receipt_capable and getattr(session,'mana_authenticated',False):
            try:
                bound=bind_job(self,session,job,member)
                if isinstance(bound, ManaJob) and isinstance(job, SharedPoolJob):
                    # Receipt validation retains its native work requirement.
                    # Ordinary pool accounting uses the separately assigned work.
                    job=SharedManaJob(bound.id,bound.template,bound.target,
                                      bound.share_limit,bound.prefix,bound.member_blob,job.share_limit,mask,member)
                else:
                    job=bound
            except (OSError,SyncError,ValueError):
                pass
        session.job=job
        return job

    def send_job(self,session):
        if session.algorithm in CLASSIC_ALGORITHMS and self.plan:
            previous = session.job
            job=self.make_job(session)
            if job is previous:
                return
            session.previous_classic_job = None
            if previous is not None and previous.template.parent == job.template.parent:
                session.previous_classic_job = (previous, time.monotonic() + CLASSIC_INFLIGHT_SECONDS)
            limit = assigned_share_target(job)
            self.send(session,dict(id=None,method="mining.set_difficulty",params=[DIFF1[session.algorithm]/limit]))
            self.send(session,dict(id=None,method="mining.notify",params=notify(job.id,job.template,job.target)))
        else: super().send_job(session)

    def require_job(self, session, job_id):
        pending = getattr(session, "previous_classic_job", None)
        if pending is not None and session.worker is not None and session.job is not None:
            previous, expires = pending
            if (previous.id == job_id and time.monotonic() <= expires and self.plan
                    and previous.template.parent == self.plan.anchor
                    and (session.algorithm in self.completed_lanes() or getattr(previous,"mask",7)!=7
                         or getattr(session.job,"mask",7)!=7)):
                # Its winner is already durable. Late work is checked at the
                # originally assigned difficulty and deduplicated in the book.
                return previous
        return super().require_job(session, job_id)

    def xmrig_job(self,job):
        result=super().xmrig_job(job)
        if getattr(job,"member",None) is not None:
            result["height"]=job.member.height
        target=assigned_share_target(job)
        limit=min((target+1)>>192,(1<<64)-1)
        result["target"]=limit.to_bytes(8,"little").hex()
        return result

    def proofs(self,anchor):
        return {name:dict(nonce=n,extra_nonce=x) for name,n,x in self.book.db.execute(
            "SELECT lane,nonce,extra FROM proofs WHERE anchor=?",(anchor,))}

    def candidate_rounds(self, anchor, full):
        proofs = self.proofs(anchor)
        if all(k in proofs for k in ALGORITHMS):
            members = {name: dict(full["members"][name]) for name in ALGORITHMS}
            mana = self.book.db.execute("SELECT blob FROM mana_winning_member WHERE anchor=?",(anchor,)).fetchone()
            if mana:
                members["randomx"]["template_blob"] = mana[0]
            yield 7, members, proofs, {}
        for mask in PAIRS:
            winners = self.timeout.solutions(anchor,mask)
            included = lanes(mask)
            if all(name in winners for name in included):
                yield (mask, {name:winners[name][1] for name in included},
                       {name:winners[name][2] for name in included},
                       {name:winners[name][0] for name in included})

    def processing_status(self):
        metrics=getattr(self,"_proof_metrics",None)
        if metrics is None:
            metrics=self._proof_metrics={"attempts":0,"acks":0,"failures":0,"retries":0,"completion_ms_total":0.0,"last_completion_ms":None,"last_error_type":None,"closing_stale":0}
        pending=self._proof_submission
        return dict(metrics,in_flight=int(pending is not None),
                    in_flight_ms=round((time.monotonic()-getattr(self,"_proof_started_at",time.monotonic()))*1000.0,3) if pending else 0,
                    pid=os.getpid(),max_in_flight=1)

    def submit_ready(self):
        # The event loop is still the sole owner of plans, sessions and the
        # ledger. The worker receives only one immutable snapshot of an
        # already complete proof set, not any nonce-search job.
        pending=self._proof_submission
        if pending is not None:
            anchor,mask,future=pending
            if not future.done():return
            self._proof_submission=None
            self.processing_status()
            elapsed=round((time.monotonic()-self._proof_started_at)*1000.0,3)
            metrics=self._proof_metrics
            metrics["last_completion_ms"]=elapsed
            metrics["completion_ms_total"]=round(metrics["completion_ms_total"]+elapsed,3)
            try:
                future.result()
            except (OSError,SyncError,ValueError,TypeError,KeyError,RuntimeError,HTTPException) as error:
                metrics["failures"]+=1
                metrics["last_error_type"]=type(error).__name__
                self._proof_retry_anchor=anchor
                self._proof_retry_after=time.monotonic()+10.0
                self._proof_failed_mask=mask
                self.last_error="Proof processing: "+type(error).__name__
                if self.plan and self.plan.anchor==anchor:self.refresh_after=0
                return
            metrics["acks"]+=1
            metrics["last_error_type"]=None
            if self.plan and self.plan.anchor==anchor:
                self.invalidate()
                self.refresh_after=0
            return
        plan=self.plan
        if plan is None:return
        if self._proof_retry_anchor==plan.anchor and time.monotonic()<self._proof_retry_after:return
        if len(self.proofs(plan.anchor))<3 and not self.book.db.execute(
                "SELECT 1 FROM timeout_proofs WHERE anchor=? GROUP BY mask HAVING count(*)=2 LIMIT 1",
                (plan.anchor,)).fetchone():return
        candidates=list(self.candidate_rounds(plan.anchor,asdict(plan)))
        if not candidates:return
        # After a rejected candidate, rotate only among distinct, complete masks
        # for this anchor. Never combine proof members of different masks.
        if self._proof_retry_anchor==plan.anchor:
            for index,candidate in enumerate(candidates):
                if candidate[0]==self._proof_failed_mask:
                    candidates=candidates[index+1:]+candidates[:index+1];break
        mask,members,proofs,_=candidates[0]
        order=lanes(mask)
        payload=dict(lane_mask=mask,templates=[members[k]["template_blob"] for k in order],
                     proofs=[dict(proofs[k]) for k in order])
        end=members[order[-1]]["height"]
        port=self.daemon_port
        def submit_snapshot():
            answer=rpc(port,"submit_cath_mining_round",payload,timeout=30)
            blocks=answer.get("blocks")
            if (not isinstance(blocks,list) or len(blocks)!=len(order)
                    or any(not isinstance(h,str) or not re.fullmatch("[0-9a-f]{64}",h) for h in blocks)
                    or answer.get("height")!=end):
                raise SyncError("Native submission acknowledgement differs from the submitted round")
        # No second submission while this future is outstanding, even if a
        # newer plan appears. Native consensus rejects an obsolete anchor.
        loop=asyncio.get_running_loop()
        self.processing_status()
        future=loop.run_in_executor(None,submit_snapshot)
        self._proof_started_at=time.monotonic()
        self._proof_metrics["attempts"]+=1
        self._proof_metrics["retries"]+=int(self._proof_retry_anchor==plan.anchor)
        self._proof_submission=(plan.anchor,mask,future)

    def check_share(self,session,job,candidate,claimed_hash=None):
        pending=self._proof_submission
        if pending is not None and pending[0]==candidate.parent:
            if pending[2].done():
                self.submit_ready()
            else:
                # A round already being submitted may have closed on the node.
                # Never credit a new share against that uncertain anchor.
                self.processing_status()
                self._proof_metrics["closing_stale"]+=1
                raise ShareError(21,"Round closing")
        if not self.plan or self.plan.anchor!=candidate.parent: raise ShareError(21,"Stale job")
        identifier = candidate.work_id
        if self.book.db.execute("SELECT 1 FROM shares WHERE id=?", (identifier,)).fetchone():
            raise ShareError(22,"Duplicate share")
        now = int(time.time())
        address = session.worker.split(".",1)[0]
        def observe(valid):
            self.parish.record(self.subject(session), address, identifier, valid, now // DAY)
        value = self.proof(candidate, job.target)
        target = assigned_share_target(job)
        wrong_hash = claimed_hash is not None and value.to_bytes(32,"little").hex() != claimed_hash
        if wrong_hash or value > target:
            if session.algorithm == "randomx":
                with self.parish_book.write():
                    observe(False)
            reason = "RandomX proof differs" if wrong_hash else "Below share difficulty"
            raise ShareError(23,"Návštěva sekty. " + reason)
        raw=None
        mask=getattr(job,"mask",7)
        member=getattr(job,"member",None)
        if isinstance(job,ManaJob) and member is not None:
            member=replace(member,template_blob=job.member_blob)
        won_full = None
        def on_accept():
            nonlocal raw
            if mask!=7 and value<=job.target:
                self.timeout.store(mask,session.algorithm,candidate,identifier,member)
            if session.algorithm!="randomx": return
            if self.parish_book is self.book: observe(True)
            else:
                with self.parish_book.write(): observe(True)
            if not isinstance(job,ManaJob) or value > job.share_limit: return
            if self.parish.profile(self.subject(session),address,now//DAY)["karma"]!="purgatory":
                first=min(m.height for m in self.plan.members.values())
                raw=self.receipts.enqueue(job,candidate.nonce,address,first)
        def on_solution():
            nonlocal won_full
            # An in-flight full job can arrive just after a timeout job was issued.
            # Freeze the exact proof template while accounting for this winner.
            if member is not None and not isinstance(job,ManaJob) and member!=self.plan.members[session.algorithm]:
                won_full=replace(self.plan,members={**self.plan.members,session.algorithm:member})
                self.book.db.execute("UPDATE plans SET plan=? WHERE anchor=?",(json.dumps(asdict(won_full)),candidate.parent))
            if isinstance(job,ManaJob):
                self.book.db.execute("INSERT INTO mana_winning_member VALUES(?,?)",(candidate.parent,job.member_blob))
        if not self.book.accept(candidate.parent,session.algorithm,address,identifier,target,candidate,
                                mask==7 and value <= job.target,now,on_accept,on_solution,solo=getattr(session,"solo",False)):
            raise ShareError(22,"Duplicate share")
        if won_full is not None:
            self.plan=won_full
        if isinstance(job, (SharedPoolJob, SharedManaJob)):
            session.shared_difficulty.accepted(target)
        if raw is not None:
            try: self.receipts.update(self.daemon_port,raw,"submit")
            except (OSError,SyncError): pass  # durable outbox is retried against the next template
        self.metrics[session.algorithm]["accepted"]+=1
        try: self.submit_ready()
        except (OSError,SyncError): self.refresh_after=0
        return True

    def reconcile(self):
        height=rpc(self.daemon_port,"get_info")["height"]
        candidates=self.book.db.execute("""SELECT p.anchor,p.height,p.plan FROM plans p
            WHERE p.height+1 < ? AND NOT EXISTS(SELECT 1 FROM rounds r WHERE r.anchor=p.anchor)
            AND ((SELECT count(*) FROM proofs b WHERE b.anchor=p.anchor)=3 OR EXISTS(
                SELECT 1 FROM timeout_proofs t WHERE t.anchor=p.anchor GROUP BY mask HAVING count(*)=2))""",
            (height,)).fetchall()
        for anchor,start,packed in candidates:
            full=json.loads(packed)
            for mask,members,proofs,winners in self.candidate_rounds(anchor,full):
                order=lanes(mask)
                if start+len(order)>height: continue
                parent=anchor; details={}
                for offset,lane in enumerate(order):
                    row=rpc(self.daemon_port,"get_block",dict(height=start+offset))
                    header=row["block_header"]
                    member=members[lane]
                    if (member["height"]!=start+offset or header["prev_hash"]!=parent or
                        header["htp_algorithm"]!=lane or not member_matches(row,anchor,member,
                        ALGORITHMS.index(lane),proofs[lane],member.get("timestamp") or full["timestamp"],mask)):
                        break
                    parent=header["hash"]
                    details[lane]=dict(height=start+offset,hash=parent,
                                       reward=json.loads(row["json"])["miner_tx"]["vout"][0]["amount"])
                if len(details)!=len(order): continue
                end=start+len(order)-1
                with self.book.write():
                    added=self.book.db.execute("INSERT OR IGNORE INTO rounds(anchor,height,last_hash,details) VALUES(?,?,?,?)",
                                               (anchor,end,parent,json.dumps(details)))
                    if added.rowcount:
                        for lane,ident in winners.items():
                            self.book.db.execute("""INSERT INTO winning_shares VALUES(?,?,?)
                                ON CONFLICT(anchor,lane) DO UPDATE SET share_id=excluded.share_id""",
                                (anchor,lane,ident))
                if added.rowcount:
                    self.confirmed_block={"hash":parent,"height":end,"message":"Habemus blok! I viděl uzel, že hash je dobrý."}
                    print("Habemus blok! I viděl uzel, že hash je dobrý. " + parent,flush=True)
                break

    def write_holiday_feed(self, feed, now):
        if self.network.name == "regtest":
            return
        ready = bool(self.plan and self.gate and self.gate.anchor == self.plan.anchor)
        save_web(feed.with_name("epiphany-" + self.network.name + ".json"), dict(
            network=self.network.wire_name, genesis=self.seed, ready=ready, observed_until=now,
            tip=self.plan.anchor if ready else None, height=self.gate.height if ready else None,
            event=self.holiday_event if ready else None))

    async def serve(self,host,ports,feed,external_payouts=False):
        async def accept(reader,writer,name):
            if len(self.sessions)>=64:
                writer.close(); await writer.wait_closed(); return
            await self.handle(name,reader,writer)
        servers=[]
        try:
            for name,port in zip(ALGORITHMS,ports,strict=True):
                servers.append(await asyncio.start_server(lambda r,w,n=name:accept(r,w,n),host,port,limit=MAX_LINE))
            last=0
            while True:
                self.refresh()
                now=int(time.time())
                if self.plan:
                    self.book.observe(now)
                else:
                    self.book.last_tick=None
                # Consume the completed worker result even if the native tip
                # changed and a replacement plan is not available yet.
                try: self.submit_ready()
                except (SyncError,OSError): self.refresh_after=0
                if now-last>=10:
                    try:
                        self.reconcile()
                        if not external_payouts:
                            settle(self.book,self.daemon_port,self.wallet)
                    except (OSError,SyncError,RuntimeError,ValueError) as exc:
                        print("CATH settlement: "+str(exc)[:150],file=sys.stderr,flush=True)
                    if feed:
                        status=self.status_snapshot(dict(zip(ALGORITHMS,ports,strict=True)))
                        block_counts={name:0 for name in ALGORITHMS}
                        for packed, in self.book.db.execute("SELECT details FROM rounds"):
                            for name in json.loads(packed):
                                if name in block_counts: block_counts[name]+=1
                        recent=self.book.history(now)
                        for lane,item in status["algorithms"].items():
                            item["blocks"]=block_counts[lane]
                            item.pop("history",None)
                            bucket=recent["900"][lane]
                            item["hashrate"]=bucket[-1][2] if bucket else None
                        mode = "native-public-development" if self.network.name == "regtest" else "native-" + self.network.name
                        self.write_holiday_feed(feed, now)
                        save_web(feed,dict(mode=mode,network=self.network.wire_name,genesis=self.seed,observed_until=now,
                                 tip=self.plan.anchor if self.plan else None,holiday_event=self.holiday_event if self.plan else None,
                                 ready=self.plan is not None,windows=recent,algorithms=status["algorithms"],
                                 processing_worker=self.processing_status(),
                                 htp_scheduler=dict(timeout_seconds=POOL_TIMEOUT_SECONDS,
                                     eligible_at=self.timeout.eligible_at,
                                     active_mask=self.timeout.mask if self.timeout.plan else 7,
                                     active_lanes=list(self.timeout.plan.members) if self.timeout.plan else list(ALGORITHMS))))
                        if getattr(self, "dashboard", None) and self.plan:
                            self.dashboard.publish(now,self.plan.members["sha256d"].height-1,self.sessions)
                    self.book.db.execute("DELETE FROM observations WHERE minute<?",((now-31622400)//60,))
                    last=now
                await asyncio.sleep(2)
        finally:
            for server in servers: server.close(); await server.wait_closed()
            # Do not cancel an in-flight native submission and start a second
            # one. The RPC has a bounded timeout; next startup reconciles it.
            pending=self._proof_submission
            if pending is not None:
                await asyncio.gather(pending[2],return_exceptions=True)
