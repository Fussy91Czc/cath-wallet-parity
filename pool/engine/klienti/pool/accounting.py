"""Durable development-pool share records and proportional CATH reward settlement."""
from collections import defaultdict
from contextlib import contextmanager
import json
from itertools import groupby
from operator import itemgetter
import sqlite3
import time

from sync_cath import rpc
from payout_batches import prepare_payout, settle_native

ALGORITHMS = ("sha256d", "scrypt", "randomx")
MINER_PAYOUT_ATOMS = 20 * 100_000_000

SCALE = 1 << 32
WINDOWS = {900: 60, 3600:60, 21600:180, 86400:600, 604800:3600,
           2592000:14400, 15552000:86400, 31536000:172800}


def allocate(reward, weights):
    total = sum(weights.values())
    if not weights or min(weights.values()) <= 0 or reward < 0:
        raise ValueError("Invalid reward or share work")
    divisions = {name: divmod(reward * work, total) for name, work in weights.items()}
    owed = {name: q for name, (q, _) in divisions.items()}
    order = sorted(weights, key=lambda name: (-divisions[name][1], name))
    for name in order[:reward - sum(owed.values())]:
        owed[name] += 1
    return owed


class Accounting:
    def __init__(self, path):
        self.db = sqlite3.connect(path, timeout=30, isolation_level=None)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("PRAGMA synchronous=FULL")
        self.db.executescript("""
          CREATE TABLE IF NOT EXISTS plans(anchor TEXT PRIMARY KEY, height INTEGER NOT NULL, plan TEXT NOT NULL);
          CREATE TABLE IF NOT EXISTS shares(id TEXT PRIMARY KEY, anchor TEXT NOT NULL, lane TEXT NOT NULL,
              address TEXT NOT NULL, units TEXT NOT NULL, submitted INTEGER NOT NULL);
          CREATE INDEX IF NOT EXISTS shares_by_anchor ON shares(anchor,lane);
          CREATE TABLE IF NOT EXISTS proofs(anchor TEXT NOT NULL, lane TEXT NOT NULL, nonce INTEGER NOT NULL,
              extra TEXT NOT NULL, PRIMARY KEY(anchor,lane));
          CREATE TABLE IF NOT EXISTS rounds(anchor TEXT PRIMARY KEY, height INTEGER NOT NULL, last_hash TEXT NOT NULL,
              details TEXT NOT NULL, state TEXT NOT NULL DEFAULT 'confirmed', txs TEXT);
          CREATE TABLE IF NOT EXISTS observations(minute INTEGER PRIMARY KEY, seconds INTEGER NOT NULL,
              sha256d REAL NOT NULL DEFAULT 0, scrypt REAL NOT NULL DEFAULT 0, randomx REAL NOT NULL DEFAULT 0);
          CREATE TABLE IF NOT EXISTS solo_shares(id TEXT PRIMARY KEY);
          CREATE TABLE IF NOT EXISTS winning_shares(anchor TEXT NOT NULL,lane TEXT NOT NULL,
              share_id TEXT NOT NULL UNIQUE,PRIMARY KEY(anchor,lane));
          CREATE TABLE IF NOT EXISTS commission_charges(anchor TEXT NOT NULL,lane TEXT NOT NULL,mode TEXT NOT NULL,
              rate_bps INTEGER NOT NULL,gross_atoms INTEGER NOT NULL,fee_atoms INTEGER NOT NULL,recipient TEXT NOT NULL,
              PRIMARY KEY(anchor,lane));
          CREATE TABLE IF NOT EXISTS miner_credits(
              earned_round TEXT NOT NULL, address TEXT NOT NULL,
              atoms INTEGER NOT NULL CHECK(typeof(atoms)='integer' AND atoms>0),
              payout_round TEXT, PRIMARY KEY(earned_round,address));
          CREATE INDEX IF NOT EXISTS unpaid_miner_credits ON miner_credits(address,earned_round)
              WHERE payout_round IS NULL;
        """)
        self.last_tick = None

    @contextmanager
    def write(self):
        self.db.execute("BEGIN IMMEDIATE")
        try:
            yield
            self.db.execute("COMMIT")
        except BaseException:
            self.db.execute("ROLLBACK")
            raise

    def accept(self, anchor, lane, address, identifier, target, candidate, solution, now,
               on_accept=None, on_solution=None, *, solo=False):
        units = (1 << 256) * SCALE // (target + 1)
        with self.write():
            cur = self.db.execute("INSERT OR IGNORE INTO shares VALUES(?,?,?,?,?,?)",
                                  (identifier, anchor, lane, address, str(units), now))
            if not cur.rowcount:
                return False
            if lane not in ALGORITHMS: raise ValueError("Unknown HTP algorithm")
            if solo:
                self.db.execute("INSERT INTO solo_shares VALUES(?)", (identifier,))
            self.db.execute(f"""INSERT INTO observations(minute,seconds,{lane}) VALUES(?,0,?)
                ON CONFLICT(minute) DO UPDATE SET {lane}={lane}+excluded.{lane}""",
                (now//60, units/SCALE))
            if solution:
                winner=self.db.execute("INSERT OR IGNORE INTO proofs VALUES(?,?,?,?)",
                                (anchor,lane,candidate.nonce,candidate.extra_nonce))
                if winner.rowcount:
                    self.db.execute("INSERT INTO winning_shares VALUES(?,?,?)", (anchor,lane,identifier))
                    if on_solution is not None:
                        on_solution()
            if on_accept is not None:
                on_accept()
        return True

    def observe(self, now):
        if self.last_tick is not None and 0 < now - self.last_tick <= 12:
            moment = self.last_tick
            with self.write():
                while moment < now:
                    end = min(now, (moment//60 + 1)*60)
                    self.db.execute("""INSERT INTO observations(minute,seconds) VALUES(?,?)
                        ON CONFLICT(minute) DO UPDATE SET seconds=min(60,seconds+excluded.seconds)""",
                        (moment//60, end-moment))
                    moment = end
        self.last_tick = now

    def history(self, now):
        result = {}
        for period, width in WINDOWS.items():
            last = self.db.execute("SELECT max(minute) FROM observations WHERE seconds>0").fetchone()[0]
            if last is None:
                result[str(period)] = {lane: [] for lane in ALGORITHMS}
                continue
            # Each row represents measured time. Keep empty time buckets out of the response.
            query = """SELECT (minute*60 / ?) AS slot, sum(seconds),sum(sha256d),sum(scrypt),sum(randomx),
                       max(minute) FROM observations WHERE minute>=? AND seconds>0 GROUP BY slot ORDER BY slot"""
            lanes = {lane:[] for lane in ALGORITHMS}
            for slot,seconds,*values in self.db.execute(query,(width, (now-period)//60)):
                for i,lane in enumerate(ALGORITHMS):
                    lanes[lane].append([int(slot),min(now, (int(values[3])+1)*60),round(values[i]/seconds,8)])
            result[str(period)] = lanes
        return result

    def distributions(self, anchor, details):
        combined = defaultdict(int)
        for lane, row in details.items():
            weights = defaultdict(int)
            for address, units in self.db.execute("SELECT address,units FROM shares WHERE anchor=? AND lane=?",(anchor,lane)):
                weights[address] += int(units)
            for addr, amount in allocate(row["reward"], weights).items():
                combined[addr] += amount
        return {a:v for a,v in sorted(combined.items()) if v}

    def payable_miners(self, anchor, height, earnings, header_hash):
        """Accrue net miner earnings and reserve whole eligible balances as part of signing."""
        if not self.db.in_transaction:
            raise RuntimeError("Miner credits require the signing transaction")
        self.db.executemany(
            "INSERT INTO miner_credits(earned_round,address,atoms) VALUES(?,?,?)",
            [(anchor, address, atoms) for address, atoms in earnings.items() if atoms])
        rows = self.db.execute("""
            WITH eligible AS (
                SELECT address FROM miner_credits WHERE payout_round IS NULL
                GROUP BY address HAVING SUM(atoms) >= ?
            )
            SELECT c.address,c.earned_round,c.atoms,r.height,r.last_hash
            FROM eligible JOIN miner_credits c USING(address)
            JOIN rounds r ON r.anchor=c.earned_round
            WHERE c.payout_round IS NULL AND r.height<=?
            ORDER BY c.address,r.height,c.earned_round""", (MINER_PAYOUT_ATOMS, height)).fetchall()
        canonical = {}
        payments = {}
        reservations = []
        for address, credits in groupby(rows, key=itemgetter(0)):
            total = 0
            sources = []
            for _, source, atoms, block_height, block_hash in credits:
                if source != anchor:
                    if block_height not in canonical:
                        canonical[block_height] = header_hash(block_height)
                    if canonical[block_height] != block_hash:
                        continue
                total += atoms
                sources.append((anchor, source, address))
            if total >= MINER_PAYOUT_ATOMS:
                payments[address] = total
                reservations.extend(sources)
        self.db.executemany("""
            UPDATE miner_credits SET payout_round=?
            WHERE earned_round=? AND address=? AND payout_round IS NULL""", reservations)
        return payments


def local_allocation(book, anchor, height, details, commission, header_hash):
    amounts, charges = commission.distribute(book, anchor, details, allocate)
    book.db.executemany("INSERT INTO commission_charges VALUES(?,?,?,?,?,?,?)", charges)
    gross = sum(row[5] for row in charges)
    if gross:
        amounts[commission.recipient] -= gross
    amounts = book.payable_miners(anchor, height, amounts, header_hash)
    if gross:
        amounts[commission.recipient] = amounts.get(commission.recipient,0) + gross
    return amounts,gross


def process_local_round(book, port, wallet, commission, validate, record):
    anchor,height,last_hash,packed,state,txdata = record
    lock_query = "SELECT 1 FROM rounds WHERE state IN ('signed','broadcast') LIMIT 1"
    if state == "confirmed" and book.db.execute(lock_query).fetchone():
        return None
    details = json.loads(packed)
    if validate:
        validate(anchor,height,last_hash,details)
    if state == "confirmed":
        if commission is None:
            raise ValueError("Missing local settlement commission")
        def header_hash(h):
            return rpc(port,"get_block_header_by_height",{"height":h})["block_header"]["hash"]
        row_query = "SELECT state,last_hash,details FROM rounds WHERE anchor=?"
        expected = ("confirmed",last_hash,packed)
        # Preview in a savepoint. Signing and verification run with the live share ledger unlocked.
        with book.write():
            if book.db.execute(row_query,(anchor,)).fetchone()!=expected or book.db.execute(lock_query).fetchone():
                return None
            book.db.execute("SAVEPOINT preview_credits")
            amounts,gross = local_allocation(book,anchor,height,details,commission,header_hash)
            book.db.execute("ROLLBACK TO preview_credits")
            book.db.execute("RELEASE preview_credits")
        saved=prepare_payout(wallet,amounts,commission.recipient,gross)
        if header_hash(height)!=last_hash:
            return None
        with book.write():
            if book.db.execute(row_query,(anchor,)).fetchone()!=expected or book.db.execute(lock_query).fetchone():
                return None
            latest = local_allocation(book,anchor,height,details,commission,header_hash)
            if latest!=(amounts,gross):
                raise RuntimeError("Payout allocation changed before signing was committed")
            txdata=json.dumps(saved)
            book.db.execute("UPDATE rounds SET state='signed',txs=? WHERE anchor=?",(txdata,anchor))
    else:
        current=book.db.execute("SELECT state,txs FROM rounds WHERE anchor=?",(anchor,)).fetchone()
        if not current or current[0] not in ("signed","broadcast") or current[1]!=txdata:
            return None
        saved=json.loads(txdata)
    confirmed = settle_native(book,anchor,wallet,saved)
    state = "paid" if confirmed else "broadcast"
    book.db.execute("UPDATE rounds SET state=? WHERE anchor=? AND state IN ('signed','broadcast')",(state,anchor))
    return state


def settle(book, port, wallet, maturity=60, validate_round=None, commission=None,local_wallet=False):
    """Persist signed metadata before relay. Repeated submission carries the same transaction hash."""
    tip = rpc(port, "get_info")["height"] - 1
    results = []
    pending = """SELECT anchor,height,last_hash,details,state,txs FROM rounds
                 WHERE state IN ('confirmed','signed','broadcast')
                 ORDER BY CASE WHEN ? AND state IN ('signed','broadcast') THEN 0 ELSE 1 END, height"""
    for anchor,height,last_hash,packed,state,txdata in book.db.execute(pending,(local_wallet,)).fetchall():
        if tip - height + 1 < maturity:
            continue
        if rpc(port,"get_block_header_by_height",{"height":height})["block_header"]["hash"] != last_hash:
            # A deep reorg can be reversed. A changed block never authorizes a replacement payment.
            continue
        if local_wallet:
            new_state=process_local_round(book,port,wallet,commission,validate_round,
                                         (anchor,height,last_hash,packed,state,txdata))
            if new_state is not None:results.append((height,new_state))
            # Independent RC2 operators process one durable round action per timer tick.
            break
        with book.write():
            record = book.db.execute("SELECT height,last_hash,details,state,txs FROM rounds WHERE anchor=?",(anchor,)).fetchone()
            if record is None:
                continue
            height,last_hash,packed,state,txdata = record
            if validate_round is not None and state != "paid":
                validate_round(anchor,height,last_hash,json.loads(packed))
            if state == "confirmed":
                details=json.loads(packed)
                if commission is None:
                    amounts=book.distributions(anchor,details)
                else:
                    amounts,charges=commission.distribute(book,anchor,details,allocate)
                    book.db.executemany("INSERT INTO commission_charges VALUES(?,?,?,?,?,?,?)",charges)
                    gross_commission = sum(charge[5] for charge in charges)
                    # The same destination may earn a mining reward as well as the operator fee.
                    if gross_commission:
                        amounts[commission.recipient] -= gross_commission
                    amounts = book.payable_miners(anchor, height, amounts, lambda h:
                        rpc(port, "get_block_header_by_height", {"height": h})["block_header"]["hash"])
                    if gross_commission:
                        amounts[commission.recipient] = amounts.get(commission.recipient, 0) + gross_commission
                dest=[dict(address=addr,amount=amount) for addr,amount in amounts.items()]
                wallet.call("refresh")
                signed=wallet.call("transfer_split",destinations=dest,ring_size=16,do_not_relay=True,get_tx_metadata=True)
                hashes, metadata, values = (signed.get(k,[]) for k in ("tx_hash_list","tx_metadata_list","amount_list"))
                if not hashes or len(hashes)!=len(metadata) or sum(values)!=sum(amounts.values()):
                    raise ValueError("Wallet signed a different allocation")
                txdata=json.dumps(list(zip(hashes,metadata,strict=True)))
                book.db.execute("UPDATE rounds SET state='signed',txs=? WHERE anchor=?",(txdata,anchor))
        if state == "paid": continue
        all_confirmed=True
        saved=json.loads(txdata)
        wallet.call("refresh")
        for txid, blob in saved:
            try:
                transfer=wallet.call("get_transfer_by_txid",txid=txid)["transfer"]
            except RuntimeError:
                transfer={}
            if transfer.get("type") == "out" and transfer.get("height",0)>0:
                continue
            all_confirmed=False
            if transfer.get("type") != "pending":
                reply=wallet.call("relay_tx",hex=blob)
                if reply.get("tx_hash") != txid: raise ValueError("Unexpected transaction after relay")
        new_state="paid" if all_confirmed else "broadcast"
        book.db.execute("UPDATE rounds SET state=? WHERE anchor=? AND state<>'paid'",(new_state,anchor))
        results.append((height,new_state))
    return results
