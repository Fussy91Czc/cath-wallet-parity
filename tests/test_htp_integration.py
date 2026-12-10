"""Pool integration regressions; no network, miner, or wallet funds are used."""
from dataclasses import asdict, replace
from pathlib import Path
import json
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "pool/engine/klienti/pool"))
import htp
import public_pool
import timeout_rounds
from accounting import Accounting
from htp import ALGORITHMS
from native_pool import Member, MiningPlan
from pool import Session, ShareError
from public_pool import PublicPool
from sync_cath import SyncError, Tip


ANCHOR = "ab" * 32
NEXT_ANCHOR = "cd" * 32
PARENT_TIME = 1000
TARGET = (1 << 240) - 1


class Writer:
    def __init__(self):
        self.messages = []

    def is_closing(self):
        return False

    def write(self, data):
        self.messages.append(json.loads(data))


def plan(mask=7, stamp=1300, anchor=ANCHOR):
    members = {}
    for offset, lane in enumerate(timeout_rounds.lanes(mask)):
        index = ALGORITHMS.index(lane)
        members[lane] = Member(100 + offset, (f"{mask:02x}" + f"{index:02x}") * 20,
                               (f"{mask:02x}" + f"{index:02x}") * 16, TARGET, stamp)
    return MiningPlan(anchor, stamp, members, True)


class TimeoutPoolIntegrationTests(unittest.TestCase):
    def setUp(self):
        self.book = Accounting(":memory:")
        self.pool = PublicPool(39471, "test-address", lambda *_: 0, self.book,
                               SimpleNamespace(call=Mock()))
        self.pool.plan = plan(stamp=PARENT_TIME + 1)
        self.tip = Tip(100, ANCHOR)
        self.book.db.execute("INSERT INTO plans VALUES(?,?,?)",
                             (ANCHOR, 100, json.dumps(asdict(self.pool.plan))))

    def tearDown(self):
        self.book.db.close()

    def refresh_at(self, stamp, monotonic=100, fresh=None, error=None):
        self.pool.timeout.next_refresh = 0
        kwargs = {"side_effect": error} if error else {"return_value": fresh or plan(stamp=stamp, mask=3)}
        with patch.object(public_pool, "rpc", return_value={"block_header": {
                "hash": self.tip.block_hash, "timestamp": PARENT_TIME}}), \
             patch.object(public_pool.time, "time", return_value=stamp), \
             patch.object(public_pool.time, "monotonic", return_value=monotonic), \
             patch.object(self.pool.timeout, "select", return_value=3), \
             patch.object(self.pool, "fresh_lane_plan", **kwargs) as fetch:
            changed = self.pool.refresh_timeout_plan(self.tip)
            return changed, fetch

    def activate_pair(self, mask=3, stamp=1300):
        self.pool.timeout.anchor = ANCHOR
        self.pool.timeout.eligible_at = PARENT_TIME + 300
        self.pool.timeout.mask = mask
        self.pool.timeout.plan = plan(mask, stamp)

    def store_winner(self, mask, lane, stamp=1300, nonce=123):
        source = plan(mask, stamp)
        session = Session(lane, Writer(), "00" * 8, worker="miner")
        self.pool.timeout.anchor = ANCHOR
        self.pool.timeout.mask = mask
        self.pool.timeout.plan = source
        job = self.pool.make_job(session)
        candidate = replace(job.template, nonce=nonce)
        with self.book.write():
            self.pool.timeout.store(mask, lane, candidate, candidate.work_id, source.members[lane])
        return job, candidate

    def test_pool_delay_is_separate_from_historical_consensus(self):
        self.assertEqual(htp.ROUND_TIMEOUT, 180)
        self.assertEqual(timeout_rounds.POOL_TIMEOUT_SECONDS, 300)

    def test_no_pair_before_five_minutes_and_pair_at_boundary(self):
        changed, fetch = self.refresh_at(PARENT_TIME + 299)
        self.assertFalse(changed)
        fetch.assert_not_called()
        self.assertIsNone(self.pool.timeout.plan)
        self.assertEqual(self.pool.timeout.eligible_at, PARENT_TIME + 300)
        changed, fetch = self.refresh_at(PARENT_TIME + 300, monotonic=111)
        self.assertTrue(changed)
        fetch.assert_called_once_with(self.tip, 3)
        self.assertEqual(self.pool.timeout.mask, 3)
        self.assertEqual(self.pool.timeout.plan.timestamp, PARENT_TIME + 300)

    def test_legacy_timing_mode_does_not_issue_pair_jobs(self):
        self.pool.plan = replace(self.pool.plan, independent_lane_timing=False)
        changed, fetch = self.refresh_at(PARENT_TIME + 600)
        self.assertFalse(changed)
        fetch.assert_not_called()
        self.assertIsNone(self.pool.timeout.plan)

    def test_transient_refresh_failure_preserves_same_valid_pair(self):
        self.activate_pair()
        original = self.pool.timeout.plan
        changed, _ = self.refresh_at(PARENT_TIME + 320, error=OSError("temporary RPC failure"))
        self.assertFalse(changed)
        self.assertIs(self.pool.timeout.plan, original)
        self.assertEqual(self.pool.timeout.mask, 3)

    def test_failed_failover_restores_sticky_selection_before_lane_recovers(self):
        # Exercise the actual selector: a failed replacement must not commit
        # its preferred mask while the miners still use the old valid pair.
        self.activate_pair(3)
        original = self.pool.timeout.plan

        def observations(sha256d, scrypt, randomx):
            self.book.db.execute("INSERT OR REPLACE INTO observations VALUES(?,?,?,?,?)",
                                 (1300 // 60, 60, sha256d, scrypt, randomx))

        observations(100, 100, 10)
        self.assertEqual(self.pool.timeout.select(self.pool.plan, 1300), 3)
        observations(100, 0, 100)  # Scrypt stopped; SHA + RandomX is viable.
        with patch.object(public_pool.time, "time", return_value=1300), \
             patch.object(public_pool.time, "monotonic", return_value=100), \
             patch.object(self.pool, "fresh_lane_plan", side_effect=OSError("temporary RPC failure")) as fetch:
            self.assertFalse(self.pool.refresh_timeout_plan(self.tip))
            fetch.assert_called_once_with(self.tip, 5)
        self.assertIs(self.pool.timeout.plan, original)
        self.assertEqual(self.pool.timeout.mask, 3)

        # Scrypt recovers before the next refresh. The still-running pair 3
        # remains healthy; stale internal selection 5 must not redirect it.
        observations(100, 100, 100)
        with patch.object(public_pool.time, "time", return_value=1320), \
             patch.object(public_pool.time, "monotonic", return_value=120), \
             patch.object(self.pool, "fresh_lane_plan", return_value=plan(3, 1320)) as fetch:
            self.assertTrue(self.pool.refresh_timeout_plan(self.tip))
            fetch.assert_called_once_with(self.tip, 3)
        self.assertEqual(self.pool.timeout.mask, 3)

    def test_stale_pair_is_not_reused_after_anchor_change(self):
        self.activate_pair()
        self.pool.plan = plan(stamp=1300, anchor=NEXT_ANCHOR)
        self.tip = Tip(102, NEXT_ANCHOR)
        self.refresh_at(PARENT_TIME + 320, error=OSError("temporary RPC failure"))
        self.assertIsNone(self.pool.timeout.plan)
        self.assertEqual(self.pool.timeout.mask, 7)

    def test_changed_target_does_not_keep_stale_pair_on_error(self):
        self.activate_pair()
        members = dict(self.pool.plan.members)
        members["sha256d"] = replace(members["sha256d"], target=TARGET // 2)
        self.pool.plan = replace(self.pool.plan, members=members)
        self.refresh_at(PARENT_TIME + 320, error=OSError("temporary RPC failure"))
        self.assertIsNone(self.pool.timeout.plan)
        self.assertEqual(self.pool.timeout.mask, 7)

    def test_invalid_fresh_template_never_replaces_valid_work(self):
        self.activate_pair()
        original = self.pool.timeout.plan
        self.refresh_at(PARENT_TIME + 320, fresh=plan(mask=3, stamp=PARENT_TIME + 299))
        self.assertEqual(self.pool.timeout.plan, original)
        self.assertEqual(self.pool.timeout.mask, 3)

    def test_stored_winning_templates_survive_refresh_and_memory_reset(self):
        _, candidate = self.store_winner(3, "sha256d", stamp=1300)
        before = self.pool.timeout.solutions(ANCHOR, 3)
        self.pool.timeout.eligible_at = PARENT_TIME + 300
        self.refresh_at(PARENT_TIME + 360, fresh=plan(mask=3, stamp=PARENT_TIME + 360))
        self.assertEqual(self.pool.timeout.solutions(ANCHOR, 3), before)
        self.assertEqual(before["sha256d"][2]["nonce"], candidate.nonce)
        self.pool.invalidate()
        self.assertIsNone(self.pool.timeout.plan)
        self.assertEqual(self.pool.timeout.solutions(ANCHOR, 3), before)
        self.assertFalse(self.pool.timeout.solutions(NEXT_ANCHOR, 3))

    def test_existing_180_second_proofs_remain_exact_submission_candidates(self):
        # A pool policy change must not rewrite a historical/native-valid proof.
        self.store_winner(3, "sha256d", stamp=PARENT_TIME + 180, nonce=111)
        self.store_winner(3, "scrypt", stamp=PARENT_TIME + 190, nonce=222)
        candidates = list(self.pool.candidate_rounds(ANCHOR, asdict(self.pool.plan)))
        self.assertEqual(len(candidates), 1)
        mask, members, proofs, winners = candidates[0]
        self.assertEqual(mask, 3)
        self.assertEqual(members["sha256d"]["timestamp"], PARENT_TIME + 180)
        self.assertEqual(members["scrypt"]["timestamp"], PARENT_TIME + 190)
        self.assertEqual([proofs[lane]["nonce"] for lane in timeout_rounds.lanes(3)], [111, 222])
        self.assertEqual(set(winners), {"sha256d", "scrypt"})

    def test_proofs_from_different_masks_are_never_combined(self):
        self.store_winner(3, "sha256d", nonce=111)
        self.store_winner(6, "scrypt", nonce=222)
        self.assertEqual(list(self.pool.candidate_rounds(ANCHOR, asdict(self.pool.plan))), [])
        self.assertEqual(len(self.pool.timeout.solutions(ANCHOR, 3)), 1)
        self.assertEqual(len(self.pool.timeout.solutions(ANCHOR, 6)), 1)

    def test_jobs_route_only_unsolved_selected_lanes_to_pair(self):
        self.store_winner(3, "sha256d")
        sessions = {lane: Session(lane, Writer(), "00" * 8, worker="miner") for lane in ALGORITHMS}
        jobs = {lane: self.pool.make_job(session) for lane, session in sessions.items()}
        self.assertEqual(jobs["sha256d"].mask, 7)
        self.assertEqual(jobs["scrypt"].mask, 3)
        self.assertEqual(jobs["randomx"].mask, 7)
        self.assertEqual(jobs["scrypt"].member, self.pool.timeout.plan.members["scrypt"])

    def test_late_classic_share_retains_original_pair_and_deduplication(self):
        self.activate_pair(3)
        session = Session("sha256d", Writer(), "00" * 8, worker="miner")
        with patch.object(public_pool.time, "monotonic", return_value=100):
            self.pool.send_job(session)
        original = session.job
        self.activate_pair(5, stamp=1310)
        with patch.object(public_pool.time, "monotonic", return_value=105):
            self.pool.send_job(session)
            self.assertEqual(session.job.mask, 5)
            accepted_job = self.pool.require_job(session, original.id)
            self.assertIs(accepted_job, original)
            candidate = replace(accepted_job.template, nonce=321)
            self.assertTrue(self.pool.check_share(session, accepted_job, candidate))
            with self.assertRaises(ShareError) as duplicate:
                self.pool.check_share(session, accepted_job, candidate)
            self.assertEqual(duplicate.exception.code, 22)
        self.assertIn("sha256d", self.pool.timeout.solutions(ANCHOR, 3))
        self.assertEqual(self.pool.timeout.solutions(ANCHOR, 5), {})
        self.assertEqual(self.book.db.execute("SELECT count(*) FROM shares").fetchone()[0], 1)
        with patch.object(public_pool.time, "monotonic", return_value=116):
            with self.assertRaises(ShareError):
                self.pool.require_job(session, original.id)


if __name__ == "__main__":
    unittest.main()
