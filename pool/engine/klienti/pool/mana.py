"""Pool observations and deterministic development rules for RandomX mana."""
from dataclasses import dataclass
from datetime import datetime, timezone

THRESHOLD = 5_000_000_000
GATE_WINDOW = 11
ATOMS = 100_000_000
CYCLE_MONTHS = 36
ERA_LIMIT = 1_000_000 * ATOMS
WORK_PER_ATOM = 2_600
DAY = 86_400
WORK_SCALE = 1 << 32


@dataclass(frozen=True)
class Gate:
    anchor: str
    height: int
    difficulty: int
    samples: int
    chain_time: int
    open: bool

    @classmethod
    def from_node(cls, result, anchor, expected_threshold=None):
        threshold = THRESHOLD if expected_threshold is None else expected_threshold
        value = int(result["difficulty"])
        samples, height = result["samples"], result["height"]
        opened = result["open"]
        if (result["anchor"] != anchor or result["threshold"] != threshold
                or not 0 < value <= 2**64 or type(samples) is not int or not 0 <= samples <= GATE_WINDOW
                or type(height) is not int or height < 0 or type(result["chain_time"]) is not int
                or type(opened) is not bool or opened != (height >= 144 and samples == GATE_WINDOW and value >= threshold)):
            raise ValueError("Inconsistent native gate snapshot")
        return cls(anchor, height, value, samples, result["chain_time"], opened)


def karma(previous, valid, total):
    if total < 20:
        return 'normal'
    if valid * 100 <= total * 40:
        return 'purgatory'
    if previous == 'purgatory' and valid * 2 < total:
        return previous
    return 'warning' if valid * 2 <= total else 'normal'


def month_number(stamp):
    utc = datetime.fromtimestamp(stamp, timezone.utc)
    return utc.year * 12 + utc.month - 1


class Parish:
    """Pool-local stats. The normal pool settlement never reads these tables."""

    def __init__(self, db):
        self.db = db
        self.db.executescript("""
          CREATE TABLE IF NOT EXISTS mana_attempts(
            subject TEXT NOT NULL, proof TEXT NOT NULL, valid INTEGER NOT NULL,
            PRIMARY KEY(subject,proof,valid));
          CREATE INDEX IF NOT EXISTS mana_recent ON mana_attempts(subject);
          CREATE TABLE IF NOT EXISTS mana_profiles(subject TEXT PRIMARY KEY, state TEXT NOT NULL);
          CREATE TABLE IF NOT EXISTS mana_activity(
            address TEXT NOT NULL, day INTEGER NOT NULL, PRIMARY KEY(address,day));
          CREATE TABLE IF NOT EXISTS mana_openings(
            height INTEGER PRIMARY KEY, anchor TEXT NOT NULL UNIQUE);
          CREATE TABLE IF NOT EXISTS mana_guardians(
            address TEXT NOT NULL, anchor TEXT NOT NULL, PRIMARY KEY(address,anchor));
          CREATE TABLE IF NOT EXISTS mana_pool_tip(
            singleton INTEGER PRIMARY KEY CHECK(singleton=1), height INTEGER, anchor TEXT, opened INTEGER);
        """)

    def transition(self, gate, canon, day):
        old = self.db.execute("SELECT height,anchor,opened FROM mana_pool_tip WHERE singleton=1").fetchone()
        if old and old[1] == gate.anchor:
            return
        if old and (old[0] > gate.height or canon(old[0]) != old[1]):
            for height, anchor in self.db.execute("SELECT height,anchor FROM mana_openings").fetchall():
                if height > gate.height or canon(height) != anchor:
                    self.db.execute("DELETE FROM mana_guardians WHERE anchor=?", (anchor,))
                    self.db.execute("DELETE FROM mana_openings WHERE anchor=?", (anchor,))
            # A disconnected observer cannot assign the date of an unobserved opening.
            old = None
        if old and not old[2] and gate.open:
            if self.db.execute("INSERT OR IGNORE INTO mana_openings VALUES(?,?)",(gate.height,gate.anchor)).rowcount:
                self.db.execute("""INSERT OR IGNORE INTO mana_guardians
                    SELECT address,? FROM mana_activity WHERE day BETWEEN ? AND ?""",
                    (gate.anchor,day-6,day))
        self.db.execute("INSERT OR REPLACE INTO mana_pool_tip VALUES(1,?,?,?)",
                        (gate.height,gate.anchor,int(gate.open)))

    def record(self, subject, address, proof, valid, day):
        fresh = self.db.execute("INSERT OR IGNORE INTO mana_attempts VALUES(?,?,?)",
                                (subject, proof, int(valid))).rowcount
        if not fresh:
            return
        if valid:
            self.db.execute("INSERT OR IGNORE INTO mana_activity VALUES(?,?)",(address, day))
        current = self.db.execute("SELECT state FROM mana_profiles WHERE subject=?", (subject,)).fetchone()
        total, good = self.db.execute("""SELECT count(*),sum(valid) FROM
            (SELECT valid FROM mana_attempts WHERE subject=? ORDER BY rowid DESC LIMIT 100)""",
            (subject,)).fetchone()
        state = karma(current[0] if current else 'normal',good,total)
        self.db.execute("INSERT OR REPLACE INTO mana_profiles VALUES(?,?)",(subject,state))

    def profile(self, subject, address, day):
        row = self.db.execute("SELECT state FROM mana_profiles WHERE subject=?",(subject,)).fetchone()
        days = self.db.execute("SELECT count(*) FROM mana_activity WHERE address=? AND day BETWEEN ? AND ?",
                               (address,day-6,day)).fetchone()[0]
        guards = self.db.execute("SELECT count(*) FROM mana_guardians WHERE address=?",(address,)).fetchone()[0]
        return dict(karma=row[0] if row else 'normal', aura=days, guardians=guards)


class ManaBudget:
    """Executable offline accounting reference. Call once for each unique, validated eligible proof in canonical order."""

    def __init__(self, activation_time):
        self.start = month_number(activation_time)
        self.month = self.start
        self.era = 0
        self.month_used = self.era_used = 0
        self.remainders = {}

    def available(self):
        cycle_month=(self.month-self.start)%CYCLE_MONTHS+1
        return ERA_LIMIT*cycle_month//CYCLE_MONTHS-self.era_used

    def settle(self, stamp, address, work_units):
        month = month_number(stamp)
        if month < self.month or type(work_units) is not int or work_units < 0:
            raise ValueError("Invalid credit order or work")
        if month != self.month:
            self.month = month
            self.month_used = 0
        era = (month-self.start)//CYCLE_MONTHS
        if era != self.era:
            self.era = era
            self.era_used = 0
            self.remainders.clear()
        allowance = self.available()
        if allowance <= 0 or not work_units:
            return 0
        total = self.remainders.get(address,0) + work_units
        atoms, fraction = divmod(total,WORK_PER_ATOM*WORK_SCALE)
        paid = min(atoms, allowance)
        if fraction and paid < allowance:
            self.remainders[address] = fraction
        else:
            self.remainders.pop(address,None)
        self.month_used += paid
        self.era_used += paid
        return paid
