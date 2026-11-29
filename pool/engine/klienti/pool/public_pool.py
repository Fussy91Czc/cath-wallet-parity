"""Serve the three CATH development Stratum lanes and account for individual native addresses."""
import argparse
import asyncio
from contextlib import nullcontext
from dataclasses import asdict
from functools import lru_cache
import json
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
from mana import DAY, Gate, Parish
from native_pool import NativePool, MiningPlan, Member
from receipts import ManaJob, Receipts, bind_job, receipt_matches_address
from pool import DIFF1, MAX_LINE, ShareError, notify
from pow import ProofOfWork, RandomX
from private_wallet import wallet_session
from sync_cath import genesis, rpc, SyncError

PORTS = (43333, 43334, 43335)


def share_target(target):
    return min((1 << 256) - 1, (target + 1) * 4 - 1)


def varint(number):
    if number < 128: return bytes([number])
    return bytes([(number & 127) | 128]) + varint(number >> 7)


def member_matches(row, anchor, member, lane, proof, stamp):
    block = json.loads(row["json"])
    extra = block["miner_tx"]["extra"]
    extra = bytes.fromhex(extra) if isinstance(extra,str) else bytes(extra)
    witness = b"CHTP\x02" + bytes([7, lane]) + struct.pack("<QI",stamp,proof["nonce"]) + bytes.fromhex(proof["extra_nonce"])
    suffix = bytes([2,len(witness)]) + witness
    if not extra.endswith(suffix): return False
    full = varint(len(extra)) + extra
    block_blob = bytes.fromhex(row["blob"])
    if block_blob.count(full) != 1: return False
    base = extra[:-len(suffix)]
    restored = block_blob.replace(full,varint(len(base))+base,1)
    pos=0
    for _ in range(3):
        while restored[pos] & 128: pos += 1
        pos += 1
    return restored[:pos] + bytes.fromhex(anchor) + restored[pos+32:] == bytes.fromhex(member["template_blob"])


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
            return MiningPlan(old["anchor"],old["timestamp"],{k:Member(**v) for k,v in old["members"].items()})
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

    def invalidate(self):
        super().invalidate()
        self.gate = None
        self.holiday_event = None

    def make_job(self,session):
        job=super().make_job(session)
        if session.algorithm=='randomx' and self.receipt_capable and getattr(session,'mana_authenticated',False):
            try:
                session.job=bind_job(self,session,job)
            except (OSError,SyncError,ValueError):
                session.job=job
        return session.job

    def send_job(self,session):
        if session.algorithm in CLASSIC_ALGORITHMS and self.plan:
            job=self.make_job(session)
            self.send(session,dict(id=None,method="mining.set_difficulty",params=[DIFF1[session.algorithm]/share_target(job.target)]))
            self.send(session,dict(id=None,method="mining.notify",params=notify(job.id,job.template,job.target)))
        else: super().send_job(session)

    def xmrig_job(self,job):
        result=super().xmrig_job(job)
        target=job.share_limit if isinstance(job,ManaJob) else share_target(job.target)
        limit=min((target+1)>>192,(1<<64)-1)
        result["target"]=limit.to_bytes(8,"little").hex()
        return result

    def proofs(self,anchor):
        return {name:dict(nonce=n,extra_nonce=x) for name,n,x in self.book.db.execute(
            "SELECT lane,nonce,extra FROM proofs WHERE anchor=?",(anchor,))}

    def submit_ready(self):
        plan=self.plan
        if not plan: return
        proofs=self.proofs(plan.anchor)
        if len(proofs)!=3: return
        bound=self.book.db.execute("SELECT blob FROM mana_winning_member WHERE anchor=?",(plan.anchor,)).fetchone()
        templates=[plan.members[k].template_blob for k in ALGORITHMS]
        if bound: templates[-1]=bound[0]
        rpc(self.daemon_port,"submit_cath_mining_round",dict(lane_mask=7,
            templates=templates,
            proofs=[proofs[k] for k in ALGORITHMS]),timeout=30)
        self.invalidate()
        self.refresh_after=0

    def check_share(self,session,job,candidate,claimed_hash=None):
        if not self.plan or self.plan.anchor!=candidate.parent: raise ShareError(21,"Stale job")
        identifier = candidate.work_id
        if self.book.db.execute("SELECT 1 FROM shares WHERE id=?", (identifier,)).fetchone():
            raise ShareError(22,"Duplicate share")
        now = int(time.time())
        address = session.worker.split(".",1)[0]
        def observe(valid):
            self.parish.record(self.subject(session), address, identifier, valid, now // DAY)
        value = self.proof(candidate, job.target)
        target = job.share_limit if isinstance(job,ManaJob) else share_target(job.target)
        wrong_hash = claimed_hash is not None and value.to_bytes(32,"little").hex() != claimed_hash
        if wrong_hash or value > target:
            if session.algorithm == "randomx":
                with self.parish_book.write():
                    observe(False)
            reason = "RandomX proof differs" if wrong_hash else "Below share difficulty"
            raise ShareError(23,"Návštěva sekty. " + reason)
        raw=None
        def on_accept():
            nonlocal raw
            if session.algorithm!="randomx": return
            if self.parish_book is self.book: observe(True)
            else:
                with self.parish_book.write(): observe(True)
            if not isinstance(job,ManaJob): return
            if self.parish.profile(self.subject(session),address,now//DAY)["karma"]!="purgatory":
                first=self.plan.members["randomx"].height-2
                raw=self.receipts.enqueue(job,candidate.nonce,address,first)
        def on_solution():
            if isinstance(job,ManaJob):
                self.book.db.execute("INSERT INTO mana_winning_member VALUES(?,?)",(candidate.parent,job.member_blob))
        if not self.book.accept(candidate.parent,session.algorithm,address,identifier,target,candidate,
                                value <= job.target,now,on_accept,on_solution,solo=getattr(session,"solo",False)):
            raise ShareError(22,"Duplicate share")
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
            WHERE p.height+2 < ? AND NOT EXISTS(SELECT 1 FROM rounds r WHERE r.anchor=p.anchor)
            AND (SELECT count(*) FROM proofs b WHERE b.anchor=p.anchor)=3""",(height,)).fetchall()
        for anchor,start,packed in candidates:
            plan=json.loads(packed)
            proofs=self.proofs(anchor)
            bound=self.book.db.execute("SELECT blob FROM mana_winning_member WHERE anchor=?",(anchor,)).fetchone()
            if bound:
                plan["members"]["randomx"]["template_blob"]=bound[0]
            parent=anchor; details={}
            for i,lane in enumerate(ALGORITHMS):
                row=rpc(self.daemon_port,"get_block",dict(height=start+i))
                header=row["block_header"]
                if (header["prev_hash"]!=parent or header["htp_algorithm"]!=lane or
                    not member_matches(row,anchor,plan["members"][lane],i,proofs[lane],plan["timestamp"])):break
                parent=header["hash"]
                details[lane]=dict(height=start+i,hash=parent,reward=json.loads(row["json"])["miner_tx"]["vout"][0]["amount"])
            if len(details)==3:
                added = self.book.db.execute("INSERT OR IGNORE INTO rounds(anchor,height,last_hash,details) VALUES(?,?,?,?)",
                                   (anchor,start+2,parent,json.dumps(details)))
                if added.rowcount:
                    self.confirmed_block={"hash":parent,"height":start+2,"message":"Habemus blok! I viděl uzel, že hash je dobrý."}
                    print("Habemus blok! I viděl uzel, že hash je dobrý. " + parent, flush=True)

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
                    try: self.submit_ready()
                    except (SyncError,OSError): self.refresh_after=0
                else:
                    self.book.last_tick=None
                if now-last>=10:
                    try:
                        self.reconcile()
                        if not external_payouts:
                            settle(self.book,self.daemon_port,self.wallet)
                    except (OSError,SyncError,RuntimeError,ValueError) as exc:
                        print("CATH settlement: "+str(exc)[:150],file=sys.stderr,flush=True)
                    if feed:
                        status=self.status_snapshot(dict(zip(ALGORITHMS,ports,strict=True)))
                        blocks=self.book.db.execute("SELECT count(*) FROM rounds").fetchone()[0]
                        recent=self.book.history(now)
                        for lane,item in status["algorithms"].items():
                            item["blocks"]=blocks
                            item.pop("history",None)
                            bucket=recent["900"][lane]
                            item["hashrate"]=bucket[-1][2] if bucket else None
                        mode = "native-public-development" if self.network.name == "regtest" else "native-" + self.network.name
                        self.write_holiday_feed(feed, now)
                        save_web(feed,dict(mode=mode,network=self.network.wire_name,genesis=self.seed,observed_until=now,
                                 tip=self.plan.anchor if self.plan else None,holiday_event=self.holiday_event if self.plan else None,
                                 ready=self.plan is not None,windows=recent,algorithms=status["algorithms"]))
                    self.book.db.execute("DELETE FROM observations WHERE minute<?",((now-31622400)//60,))
                    last=now
                await asyncio.sleep(2)
        finally:
            for server in servers: server.close(); await server.wait_closed()


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--home",type=Path,required=True);cli.add_argument("--node-port",type=int,default=39171)
    cli.add_argument("--wallet-port",type=int,default=39221)
    cli.add_argument("--external-payouts",action="store_true",
                     help="Let the separate local CATH payout service settle recorded rounds")
    cli.add_argument("--replica-node-port",type=int,help="Independent local CATH replica for external payouts")
    cli.add_argument("--bind",default="127.0.0.1");cli.add_argument("--ports",nargs=3,type=int,default=PORTS)
    cli.add_argument("--feed",type=Path)
    cli.add_argument("--parish-db",type=Path,help="Shared operator ledger for signed sessions at cooperating pools")
    cli.add_argument("--mana-units",type=int,help="Assigned work per authenticated RX share")
    cli.add_argument("--network", choices=NETWORKS, default="regtest")
    opts=cli.parse_args()
    if opts.mana_units is not None and not 1<=opts.mana_units<=2**64-1: cli.error("invalid mana work")
    home=opts.home.resolve()
    network = NETWORKS[opts.network]
    if genesis(opts.node_port) != network.genesis or not network.matches_node(rpc(opts.node_port, "get_info")):
        raise ValueError("Unexpected CATH node network, genesis or staking schedule")
    # Financial records and wallet files belong to exactly one chain.
    if network.name != "regtest":
        home = home / network.name
        if opts.parish_db:
            opts.parish_db = opts.parish_db.parent / network.name / opts.parish_db.name
            opts.parish_db.parent.mkdir(parents=True, exist_ok=True)
    home.mkdir(parents=True, exist_ok=True)

    if opts.external_payouts:
        if not opts.replica_node_port:
            cli.error("--external-payouts requires --replica-node-port")
        sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
        from cath_payout import Worker
        worker = Worker(home, network, (opts.node_port, opts.replica_node_port), opts.wallet_port)
        worker.chain_tip()
        api = worker.public_validator()
        if api is None:
            cli.error("The local payout wallet and pinned pool address must be provisioned first")
        session = nullcontext(api)
    else:
        session = wallet_session(home,"pool",opts.node_port,opts.wallet_port, binary_dir=opts.home.resolve()/"bin")
    with session as wallet:
        addr=wallet.call("get_address")["address"]
        with RandomX(opts.home.resolve()/"lib/librandomx.so",bytes.fromhex(network.genesis)) as rx:
            pool=PublicPool(opts.node_port,addr,ProofOfWork(rx),Accounting(home/"pool-work.sqlite3"),wallet,
                            Accounting(opts.parish_db) if opts.parish_db else None,opts.mana_units,seed=network.genesis,
                            network=network,commission=worker.commission() if opts.external_payouts else None)
            asyncio.run(pool.serve(opts.bind,opts.ports,opts.feed,external_payouts=opts.external_payouts))


if __name__=="__main__": main()
