"""Behavioral regressions for pool scheduling, separate from native consensus."""
from dataclasses import dataclass
from pathlib import Path
import sqlite3
import sys
from types import SimpleNamespace
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "pool/engine/klienti/pool"))
from htp import ALGORITHMS, ROUND_TIMEOUT
from timeout_rounds import POOL_TIMEOUT_SECONDS, TimeoutRounds


@dataclass(frozen=True)
class StoredMember:
    target: int
    template_blob: str = "ab"


class TimeoutSelectionTests(unittest.TestCase):
    def setUp(self):
        self.db = sqlite3.connect(":memory:")
        self.addCleanup(self.db.close)
        self.db.execute("""CREATE TABLE observations(
            minute INTEGER PRIMARY KEY, seconds INTEGER NOT NULL,
            sha256d REAL NOT NULL, scrypt REAL NOT NULL, randomx REAL NOT NULL)""")
        self.rounds = TimeoutRounds(self.db)
        self.now = 12_000
        self.full = self.plan("anchor-a")
        self.rounds.eligible_at = self.now

    def plan(self, anchor, work=(1000, 1000, 1000)):
        return SimpleNamespace(anchor=anchor, members={
            lane: StoredMember((1 << 256) // units - 1)
            for lane, units in zip(ALGORITHMS, work)
        })

    def observe(self, now, work=(1000, 1000, 1000)):
        self.db.execute("INSERT OR REPLACE INTO observations VALUES(?,60,?,?,?)",
                        (now // 60, *work))

    def proof(self, mask, lane, anchor=None):
        candidate = SimpleNamespace(parent=anchor or self.full.anchor,
                                    nonce=123, extra_nonce="00" * 8)
        self.rounds.store(mask, lane, candidate, f"share-{mask}-{lane}",
                          self.full.members[lane])

    def proof_rows(self):
        return self.db.execute("SELECT * FROM timeout_proofs ORDER BY anchor,mask,lane").fetchall()

    def test_pool_delay_does_not_change_historical_consensus_timeout(self):
        self.assertEqual(POOL_TIMEOUT_SECONDS, 300)
        self.assertEqual(ROUND_TIMEOUT, 180)

    def test_healthy_pair_does_not_rotate_at_old_thirty_second_boundaries(self):
        selected = []
        for offset in range(0, 601, 30):
            self.observe(self.now + offset)
            selected.append(self.rounds.select(self.full, self.now + offset))
        self.assertEqual(selected, [3] * len(selected))

    def test_healthy_partial_pair_stays_together(self):
        self.proof(3, "sha256d")
        before = self.proof_rows()
        selected = []
        for offset in range(0, 601, 30):
            self.observe(self.now + offset)
            selected.append(self.rounds.select(self.full, self.now + offset))
        self.assertEqual(selected, [3] * len(selected))
        self.assertEqual(self.proof_rows(), before)

    def test_targets_and_work_both_affect_initial_selection(self):
        self.full = self.plan("different-work", work=(100_000, 1000, 1))
        self.observe(self.now, work=(1_000_000_000, 1000, 1000))
        self.assertEqual(self.rounds.select(self.full, self.now), 5)

    def test_proof_for_other_mask_cannot_complete_current_pair(self):
        self.proof(3, "sha256d")
        self.proof(6, "scrypt")
        self.observe(self.now, work=(10, 100, 1000))
        # Pair 3 still needs Scrypt. Pair 6 only needs the much faster RandomX.
        self.assertEqual(self.rounds.select(self.full, self.now), 6)
        self.assertEqual(set(self.rounds.solutions(self.full.anchor, 3)), {"sha256d"})
        self.assertEqual(set(self.rounds.solutions(self.full.anchor, 6)), {"scrypt"})

    def test_rate_fluctuations_do_not_interrupt_a_healthy_pair(self):
        self.observe(self.now, work=(1000, 1000, 1))
        self.assertEqual(self.rounds.select(self.full, self.now), 3)
        self.observe(self.now + 60, work=(1000, 1, 1_000_000))
        self.assertEqual(self.rounds.select(self.full, self.now + 60), 3)

    def test_no_block_for_an_hour_is_not_an_outage_with_accepted_work(self):
        for offset in range(0, 3601, 60):
            self.observe(self.now + offset)
            self.assertEqual(self.rounds.select(self.full, self.now + offset), 3)
        self.assertEqual(self.proof_rows(), [])

    def test_sustained_missing_lane_fails_over_without_losing_proof(self):
        self.proof(3, "sha256d")
        before = self.proof_rows()
        self.observe(self.now)
        self.assertEqual(self.rounds.select(self.full, self.now), 3)
        # Brief silence is insufficient; the original lane still has work in
        # the conservative five-minute observation window.
        self.observe(self.now + 300, work=(1000, 0, 1000))
        self.assertEqual(self.rounds.select(self.full, self.now + 300), 3)
        self.observe(self.now + 360, work=(1000, 0, 1000))
        self.assertEqual(self.rounds.select(self.full, self.now + 360), 5)
        self.assertEqual(self.proof_rows(), before)
        # Recovery of Scrypt does not bounce work back to the old pair.
        self.observe(self.now + 420)
        self.assertEqual(self.rounds.select(self.full, self.now + 420), 5)

    def test_a_solved_lane_need_not_remain_active(self):
        self.proof(3, "scrypt")
        self.observe(self.now, work=(1000, 0, 1_000_000))
        self.assertEqual(self.rounds.select(self.full, self.now), 3)
        for offset in (60, 300, 360, 600):
            self.observe(self.now + offset, work=(1000, 0, 1_000_000))
            self.assertEqual(self.rounds.select(self.full, self.now + offset), 3)

    def test_no_viable_alternative_does_not_cycle_masks(self):
        self.observe(self.now)
        self.assertEqual(self.rounds.select(self.full, self.now), 3)
        for offset in range(360, 721, 30):
            self.observe(self.now + offset, work=(0, 0, 1000))
            self.assertEqual(self.rounds.select(self.full, self.now + offset), 3)

    def test_complete_stored_pair_is_selected_even_without_hashpower(self):
        self.observe(self.now)
        self.assertEqual(self.rounds.select(self.full, self.now), 3)
        self.proof(6, "scrypt")
        self.proof(6, "randomx")
        self.assertEqual(self.rounds.select(self.full, self.now + 360), 6)

    def test_new_anchor_reselects_and_does_not_reuse_prior_proofs(self):
        self.proof(3, "sha256d")
        self.observe(self.now)
        self.assertEqual(self.rounds.select(self.full, self.now), 3)
        self.full = self.plan("anchor-b", work=(100_000, 1, 1))
        self.assertEqual(self.rounds.select(self.full, self.now), 6)
        self.assertEqual(self.rounds.solutions(self.full.anchor, 3), {})

    def test_same_anchor_template_reset_does_not_rerank_healthy_pair(self):
        self.observe(self.now, work=(1000, 1000, 1))
        self.assertEqual(self.rounds.select(self.full, self.now), 3)
        self.observe(self.now + 60, work=(1000, 1, 1_000_000))
        self.rounds.reset()
        self.assertEqual(self.rounds.select(self.full, self.now + 60), 3)
        self.full = self.plan("anchor-b")
        self.assertEqual(self.rounds.select(self.full, self.now + 60), 5)

    def test_reset_and_reconstruction_keep_durable_proofs(self):
        self.proof(5, "randomx")
        self.observe(self.now)
        before = self.proof_rows()
        self.assertEqual(self.rounds.select(self.full, self.now), 5)
        self.rounds.reset()
        self.assertEqual(self.proof_rows(), before)
        self.assertEqual(self.rounds.select(self.full, self.now), 5)
        self.rounds = TimeoutRounds(self.db)
        self.assertEqual(self.proof_rows(), before)
        self.assertEqual(self.rounds.select(self.full, self.now), 5)

    def test_select_does_not_write_accounting_or_proof_tables(self):
        self.observe(self.now)
        before = self.db.total_changes
        for offset in range(0, 180, 30):
            self.rounds.select(self.full, self.now + offset)
        self.assertEqual(self.db.total_changes, before)


if __name__ == "__main__":
    unittest.main()
