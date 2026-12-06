"""Offline regression tests for CATH per-session share targets and HTP templates.

Run: python3 pool/engine/qa/mining_vardiff.py
Uses the installed engine, mock PoW/RPC and in-memory SQLite.
No mining loops, native signing, private keys or network connections.
"""
import sys
sys.dont_write_bytecode = True
from dataclasses import asdict, replace
import json
import os
from pathlib import Path
import struct
import unittest
from unittest.mock import patch

ENGINE = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ENGINE / "klienti/pool"), str(ENGINE / "klienti"), str(ENGINE / "owner"), str(ENGINE)]
def safety(event, args):
    # ctypes uses this read-only inventory while importing the existing verifier.
    if event == "subprocess.Popen" and args[1] == ["/sbin/ldconfig", "-p"]:
        return
    if event in ("socket.connect", "socket.bind", "socket.getaddrinfo", "subprocess.Popen", "os.system"):
        raise AssertionError("External operation forbidden in compatibility fixture: " + event)
    if event == "sqlite3.connect" and args[0] != ":memory:":
        raise AssertionError("This compatibility fixture permits only SQLite :memory:")
sys.addaudithook(safety)
os.sched_setaffinity(0, {min(os.sched_getaffinity(0))})

import accounting
from cath_networks import NETWORKS
from commission import Commission
import native_pool
import public_pool
import receipts
from pool import Session, ShareError, DIFF1
from pow import header
from compact import compact
from sync_cath import SyncError, Tip

MAX = (1 << 256) - 1
TARGET = MAX // (1 << 36)
ANCHOR = "ab" * 32
ADDRESS = "C46Lpc1JLGgizomj3pQxaKjB7yUL2j3fKTZMmBME5m4uHAr9Mteo4ca8jNoxSwx8p9MsygNY5yfnhfBnuEGvJmfyBZU5444"
ALGOS = ("sha256d", "scrypt", "randomx")

class Wallet:
    def call(self, method, **kwargs):
        if method != "validate_address":
            raise AssertionError("Fake wallet only permits public address validation")
        return {"valid": True, "integrated": False, "subaddress": False}

class Writer:
    def __init__(self):
        self.messages = []
    def write(self, data):
        self.messages.append(json.loads(data))
    def is_closing(self):
        return False

class Proof:
    def __init__(self):
        self.value = TARGET + 1
        self.targets = []
    def __call__(self, candidate, target):
        self.targets.append(target)
        return self.value

class Compatibility(unittest.TestCase):
    def setUp(self):
        self.book = accounting.Accounting(":memory:")
        self.proof = Proof()
        self.pool = public_pool.PublicPool(0, ADDRESS, self.proof, self.book, Wallet(),
            seed=NETWORKS["mainnet"].genesis, network=NETWORKS["mainnet"],
            commission=Commission("founder", "fixture"))
        self.pool.plan = native_pool.MiningPlan(ANCHOR, 100,
            {algo: native_pool.Member(300+i, "00", "cd"*32, TARGET, 122+i)
             for i,algo in enumerate(ALGOS)}, True)
        self.pool.submit_ready = lambda: None
        self.pool.mana_salt = lambda: 7

    def tearDown(self):
        self.book.db.close()

    def session(self, algo, solo=True, address=ADDRESS, mana=False):
        s = Session(algo, Writer(), "01020304")
        self.pool.select_mode(s, "solo" if solo else "x")
        s.worker = address + ".fixture"
        s.xmrig = algo == "randomx"
        s.mana_authenticated = mana
        s.shared_difficulty = public_pool.SharedDifficulty(work=8, minimum=8)
        self.pool.sessions.add(s)
        return s

    def submit(self, s, nonce, value):
        job = self.pool.make_job(s)
        candidate = replace(job.template, nonce=nonce, extra_nonce="0102030405060708")
        self.proof.value = value
        claimed = value.to_bytes(32, "little").hex() if s.algorithm == "randomx" else None
        self.assertTrue(self.pool.check_share(s, job, candidate, claimed))
        return job, candidate



    def test_all_algorithms_solo_accounting_and_native_target(self):
        for algo in ALGOS:
            s = self.session(algo)
            job, candidate = self.submit(s, 1, TARGET + 1)
            self.assertEqual(job.target, TARGET)
            self.assertEqual(job.template.timestamp, self.pool.plan.members[algo].timestamp)
            self.assertEqual(self.proof.targets[-1], TARGET)
            row = self.book.db.execute("SELECT units FROM shares s JOIN solo_shares q ON q.id=s.id WHERE s.id=?",
                                       (candidate.work_id,)).fetchone()
            self.assertEqual(row, (str(8 * accounting.SCALE),))
        self.assertEqual(self.book.db.execute("SELECT count(*) FROM proofs").fetchone()[0], 0)
        self.assertEqual(self.book.db.execute("SELECT count(*) FROM solo_shares").fetchone()[0], 3)

    def test_easy_solo_shares_do_not_take_shared_rewards(self):
        for algo in ALGOS:
            self.submit(self.session(algo, True, "solo-observer"), 1, TARGET + 1)
            self.submit(self.session(algo, False, "shared-winner"), 2, TARGET)
        details = {algo: {"reward": 100_000} for algo in ALGOS}
        money, charges = self.pool.commission.distribute(self.book, ANCHOR, details, accounting.allocate)
        self.assertEqual(money, {"founder": 3000, "shared-winner": 297000})
        self.assertTrue(all(c[2:4] == ("shared", 100) for c in charges))
        self.assertNotIn("solo-observer", money)

    def test_solo_native_winner_keeps_full_net_reward(self):
        for algo in ALGOS:
            self.submit(self.session(algo, False, "shared-observer"), 1, TARGET + 1)
            self.submit(self.session(algo, True, "solo-winner"), 2, TARGET)
        details = {algo: {"reward": 100_000} for algo in ALGOS}
        money, charges = self.pool.commission.distribute(self.book, ANCHOR, details, accounting.allocate)
        self.assertEqual(money, {"founder": 6000, "solo-winner": 294000})
        self.assertTrue(all(c[2:4] == ("solo", 200) for c in charges))

    def test_wire_share_target_separate_from_native_bits(self):
        for algo in ALGOS[:2]:
            s = self.session(algo)
            self.pool.send_job(s)
            diff, notify = s.writer.messages[-2:]
            self.assertEqual(diff["params"], [DIFF1[algo] / s.job.share_limit])
            self.assertEqual(notify["params"][6], f"{compact(TARGET):08x}")

    def mana_rpc(self, port, method, params=None, **kwargs):
        self.assertEqual(method, "cath_mana")
        if params["action"] == "bind":
            self.assertEqual(params["units"], 64)
            return dict(state="bound", prefix="00"*160, digest="ef"*32, block_blob="12"*64)
        self.assertEqual(params["action"], "submit")
        return dict(state="pending", digest="ee"*32)

    def mana_job(self):
        self.pool.receipt_capable = True
        self.pool.mana_units = 64
        s = self.session("randomx", True, mana=True)
        return s, self.pool.make_job(s)

    def test_mana_binding_uses_refreshed_member_timestamp_and_original_native_header(self):
        with patch("receipts.rpc", self.mana_rpc):
            s, job = self.mana_job()
        self.assertIsInstance(job, public_pool.SharedManaJob)
        self.assertEqual(job.template.timestamp, 124)
        self.assertNotEqual(job.template.timestamp, self.pool.plan.timestamp)
        self.assertEqual(job.target, TARGET)
        self.assertEqual(job.share_limit, (1 << 256)//64 - 1)
        self.assertEqual(job.pool_share_limit, (1 << 256)//8 - 1)
        wire = self.pool.xmrig_job(job)
        self.assertEqual(bytes.fromhex(wire["blob"]), header(job.template, TARGET))
        self.assertEqual(int.from_bytes(bytes.fromhex(wire["blob"])[-8:], "little"), 124)
        self.assertEqual(int.from_bytes(bytes.fromhex(wire["target"]), "little"),
                         min((job.pool_share_limit+1)>>192,(1<<64)-1))

    def test_easy_mana_pool_share_does_not_issue_receipt(self):
        with patch("receipts.rpc", self.mana_rpc):
            s, job = self.mana_job()
            candidate = replace(job.template, nonce=1)
            self.proof.value = (job.share_limit + job.pool_share_limit)//2
            self.assertTrue(self.pool.check_share(s, job, candidate))
        self.assertEqual(self.book.db.execute("SELECT count(*) FROM shares").fetchone()[0], 1)
        self.assertEqual(self.book.db.execute("SELECT count(*) FROM mana_receipts").fetchone()[0], 0)
        self.assertEqual(self.book.db.execute("SELECT count(*) FROM proofs").fetchone()[0], 0)

    def test_mana_threshold_queues_receipt_without_claiming_native_block(self):
        with patch("receipts.rpc", self.mana_rpc):
            s, job = self.mana_job()
            candidate = replace(job.template, nonce=2)
            self.proof.value = job.share_limit
            self.assertGreater(self.proof.value, TARGET)
            self.assertTrue(self.pool.check_share(s, job, candidate))
        self.assertEqual(self.book.db.execute("SELECT units,state FROM mana_receipts").fetchone(), ("64","pending"))
        self.assertEqual(self.book.db.execute("SELECT count(*) FROM proofs").fetchone()[0], 0)

    def test_native_mana_solution_preserves_bound_member(self):
        with patch("receipts.rpc", self.mana_rpc):
            s, job = self.mana_job()
            self.proof.value = TARGET
            self.assertTrue(self.pool.check_share(s, job, replace(job.template, nonce=3)))
        self.assertEqual(self.book.db.execute("SELECT blob FROM mana_winning_member WHERE anchor=?", (ANCHOR,)).fetchone(),
                         (job.member_blob,))
        self.assertEqual(self.book.db.execute("SELECT lane FROM proofs WHERE anchor=?", (ANCHOR,)).fetchone(), ("randomx",))

    def test_mana_binding_failure_falls_back_to_easy_ordinary_share(self):
        with patch("receipts.rpc", side_effect=OSError("isolated bind unavailable")):
            s, job = self.mana_job()
        self.assertIsInstance(job, public_pool.SharedPoolJob)
        self.assertNotIsInstance(job, public_pool.SharedManaJob)
        self.assertEqual(job.template.timestamp, 124)
        self.assertGreater(job.share_limit, TARGET)

    def test_solved_member_frozen_while_unsolved_templates_refresh(self):
        s = self.session("sha256d")
        job, candidate = self.submit(s, 4, TARGET)
        self.book.db.execute("INSERT INTO plans VALUES(?,?,?)",
                             (ANCHOR,300,json.dumps(asdict(self.pool.plan))))
        original = self.pool.plan.members["sha256d"]
        fresh = native_pool.MiningPlan(ANCHOR,200,
            {algo: replace(member,timestamp=200+i,template_blob="55")
             for i,(algo,member) in enumerate(self.pool.plan.members.items())},True)
        s.shared_difficulty.started -= 61
        self.pool.next_lane_refresh = 0
        with patch.object(self.pool,"fresh_lane_plan",return_value=fresh), patch("public_pool.rpc",return_value={"block_header":{"hash":ANCHOR,"timestamp":int(__import__("time").time())}}):
            self.pool.refresh_lane_jobs(Tip(300,ANCHOR))
        self.assertIs(self.pool.plan.members["sha256d"],original)
        # Production 1.2.0 serves fresh classic ordinary-share templates
        # while the durable winning proof is still pinned to the old member.
        self.assertEqual(s.job.template.timestamp,200)
        self.assertEqual(s.job.target,job.target)
        self.assertIs(self.pool.require_job(s,job.id),job)
        winner=self.pool.proofs(ANCHOR)["sha256d"].copy()
        self.submit(s,5,TARGET)
        self.assertEqual(self.pool.proofs(ANCHOR)["sha256d"],winner)
        self.assertIs(self.pool.plan.members["sha256d"],original)
        self.assertEqual(self.pool.plan.members["randomx"].timestamp,202)
        self.assertEqual(self.book.db.execute("SELECT count(*) FROM proofs").fetchone()[0],1)
        stored=json.loads(self.book.db.execute("SELECT plan FROM plans").fetchone()[0])
        self.assertEqual(stored["members"]["sha256d"]["timestamp"],122)

    def test_member_reconcile_restores_proof_time_when_closure_time_varint_width_differs(self):
        lane = 0
        stamp = 50
        nonce = 7
        extra_nonce = "1122334455667788"
        base = b"\x01" + bytes.fromhex("44"*32)
        witness=b"CHTP\x02"+bytes([7,lane])+struct.pack("<QI",stamp,nonce)+bytes.fromhex(extra_nonce)
        extended=base+bytes([2,len(witness)])+witness
        prefix=public_pool.varint(12)+public_pool.varint(12)
        template=prefix+public_pool.varint(stamp)+bytes.fromhex(ANCHOR)+b"fixed"+public_pool.varint(len(base))+base
        block=prefix+public_pool.varint(300)+bytes.fromhex("ef"*32)+b"fixed"+public_pool.varint(len(extended))+extended
        row={"json":json.dumps({"miner_tx":{"extra":extended.hex()}}),"blob":block.hex()}
        member={"template_blob":template.hex()}
        proof={"nonce":nonce,"extra_nonce":extra_nonce}
        self.assertTrue(public_pool.member_matches(row,ANCHOR,member,lane,proof,stamp))
        self.assertFalse(public_pool.member_matches(row,ANCHOR,member,lane,{**proof,"nonce":nonce+1},stamp))

    def test_old_plan_shape_loads_with_legacy_timestamp_fallback(self):
        members={algo:native_pool.Member(300+i,"00","cd"*32,TARGET) for i,algo in enumerate(ALGOS)}
        self.pool.plan=native_pool.MiningPlan(ANCHOR,80,members)
        job=self.pool.make_job(self.session("scrypt"))
        self.assertEqual(job.template.timestamp,80)
        self.assertFalse(self.pool.plan.independent_lane_timing)

if __name__=="__main__":
    result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(Compatibility))
    print(json.dumps({"test_kind":"MINING_VARDIFF_COMPATIBILITY_MOCK_POW",
                      "tests":result.testsRun,"failures":len(result.failures),"errors":len(result.errors),
                      "mining":False,"network":False,"ledger":":memory:"},sort_keys=True))
    raise SystemExit(0 if result.wasSuccessful() else 1)

