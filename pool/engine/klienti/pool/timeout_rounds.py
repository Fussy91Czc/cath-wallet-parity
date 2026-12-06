"""Persist mask-specific CATH block solutions; shares stay in the ordinary pool ledger."""
from dataclasses import asdict
import json
from htp import ALGORITHMS

PAIRS = (3, 5, 6)


def lanes(mask):
    return tuple(name for index, name in enumerate(ALGORITHMS) if mask & (1 << index))


class TimeoutRounds:
    def __init__(self, db):
        self.db = db
        db.execute("""CREATE TABLE IF NOT EXISTS timeout_proofs(
            anchor TEXT NOT NULL, mask INTEGER NOT NULL CHECK(mask IN (3,5,6)),
            lane TEXT NOT NULL, share_id TEXT NOT NULL, member TEXT NOT NULL,
            nonce INTEGER NOT NULL, extra TEXT NOT NULL, PRIMARY KEY(anchor,mask,lane))""")
        self.reset()

    def reset(self):
        self.anchor = None
        self.eligible_at = None
        self.plan = None
        self.mask = 7
        self.next_refresh = 0.0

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
        # Prefer the pair with the least outstanding expected work for the
        # observed lane rates. Rotate through all pairs and the full round so
        # a disconnected worker or an inaccurate rate cannot block progress.
        slot = ((now-self.eligible_at)//30) % 6
        if slot == 3:
            return 7
        totals = self.db.execute("""SELECT SUM(sha256d),SUM(scrypt),SUM(randomx)
             FROM observations WHERE minute BETWEEN ? AND ?""", ((now-300)//60, now//60)).fetchone()
        rates = dict(zip(ALGORITHMS, totals))
        done = set(self.db.execute("SELECT mask,lane FROM timeout_proofs WHERE anchor=?", (full.anchor,)))
        def remaining(mask):
            missing = [name for name in lanes(mask) if (mask,name) not in done]
            return (sum(not rates.get(k) for k in missing),
                    sum(2**256/(full.members[k].target+1)/rates[k] for k in missing if rates.get(k)),mask)
        ordered = sorted(PAIRS,key=remaining)
        return ordered[{0:0,1:0,2:1,4:0,5:2}[slot]]
