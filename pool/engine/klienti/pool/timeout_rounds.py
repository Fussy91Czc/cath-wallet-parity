"""Persist mask-specific CATH block solutions; shares stay in the ordinary pool ledger."""
from dataclasses import asdict
import json
from htp import ALGORITHMS

PAIRS = (3, 5, 6)
# This is a pool scheduling delay, not the native consensus timeout. Historical
# two-lane rounds must continue to be validated under their original rules.
POOL_TIMEOUT_SECONDS = 300
WORK_WINDOW_SECONDS = 300


def lanes(mask):
    return tuple(name for index, name in enumerate(ALGORITHMS) if mask & (1 << index))


class TimeoutRounds:
    def __init__(self, db):
        self.db = db
        db.execute("""CREATE TABLE IF NOT EXISTS timeout_proofs(
            anchor TEXT NOT NULL, mask INTEGER NOT NULL CHECK(mask IN (3,5,6)),
            lane TEXT NOT NULL, share_id TEXT NOT NULL, member TEXT NOT NULL,
            nonce INTEGER NOT NULL, extra TEXT NOT NULL, PRIMARY KEY(anchor,mask,lane))""")
        self._selection_anchor = None
        self._selected_mask = None
        self.reset()

    def reset(self):
        self.anchor = None
        self.eligible_at = None
        self.plan = None
        self.mask = 7
        self.next_refresh = 0.0
        # A mempool update can invalidate templates without changing the
        # chain anchor. Keep the chosen pair; select() handles a new anchor.

    def store(self, mask, lane, candidate, share_id, member):
        # Called inside the same transaction which inserts the verified share.
        self.db.execute("""INSERT OR IGNORE INTO timeout_proofs
            (anchor,mask,lane,share_id,member,nonce,extra) VALUES(?,?,?,?,?,?,?)""",
            (candidate.parent,mask,lane,share_id,json.dumps(asdict(member)),candidate.nonce,candidate.extra_nonce))

    def solutions(self, anchor, mask):
        rows = self.db.execute("""SELECT lane,share_id,member,nonce,extra FROM timeout_proofs
            WHERE anchor=? AND mask=?""", (anchor,mask))
        return {lane:(ident,json.loads(member),dict(nonce=nonce,extra_nonce=extra))
                for lane,ident,member,nonce,extra in rows}

    def select(self, full, now):
        # Accepted share work, not the time since a block solution, indicates
        # whether a lane is still working. Minute buckets conservatively keep
        # a lane available for at least five minutes after its last work.
        totals = self.db.execute("""SELECT SUM(sha256d),SUM(scrypt),SUM(randomx)
             FROM observations WHERE minute BETWEEN ? AND ?""",
             ((now-WORK_WINDOW_SECONDS)//60, now//60)).fetchone()
        rates = dict(zip(ALGORITHMS, (value or 0 for value in totals)))
        done = set(self.db.execute("SELECT mask,lane FROM timeout_proofs WHERE anchor=?", (full.anchor,)))
        def missing(mask):
            return [name for name in lanes(mask) if (mask,name) not in done]
        def remaining(mask):
            needed = missing(mask)
            # The observation duration is common to all lanes, so the work
            # sums give the same ordering as normalized hash rates.
            return (sum(rates[k] <= 0 for k in needed),
                    sum(2**256/(full.members[k].target+1)/rates[k]
                        for k in needed if rates[k] > 0),mask)
        best = min(PAIRS,key=remaining)
        current = self._selected_mask if self._selection_anchor == full.anchor else None
        if current is None:
            chosen = best
        elif not missing(current):
            chosen = current
        elif not missing(best):
            chosen = best
        elif all(rates[k] > 0 for k in missing(current)):
            # Keep healthy work together even if estimates fluctuate. Proofs
            # for different masks cannot be combined into one native round.
            chosen = current
        elif remaining(best)[0] == 0:
            # Fail over only to a pair whose missing lanes have recent work.
            chosen = best
        else:
            # No viable alternative: cycling cannot create missing hashpower.
            chosen = current
        self._selection_anchor, self._selected_mask = full.anchor, chosen
        return chosen

