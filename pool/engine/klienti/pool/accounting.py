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
MAX_GROUP_ROUNDS = 32
GROUP_MEMBER_FORMAT = "cath-native-round-member-v1"
ADAPTIVE_BUDGET_SECONDS = 240


class UnsignedGroupTooLarge(RuntimeError):
    """Only raised before a group journal has been committed."""
    def __init__(self, cause):
        super().__init__("Native unsigned group input selection failed")
        self.cause = cause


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
          CREATE TABLE IF NOT EXISTS payout_group_members(
              anchor TEXT PRIMARY KEY, payout_anchor TEXT NOT NULL);
          CREATE INDEX IF NOT EXISTS payout_group_leaders ON payout_group_members(payout_anchor);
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
    lock_query = "SELECT 1 FROM rounds WHERE state IN ('signed','broadcast','grouped') LIMIT 1"
    if state == "confirmed" and book.db.execute(lock_query).fetchone():
        return None
    details = json.loads(packed)
    members = book.db.execute("""SELECT r.anchor,r.height,r.last_hash,r.details
        FROM payout_group_members g JOIN rounds r ON r.anchor=g.anchor
        WHERE g.payout_anchor=? ORDER BY r.height""", (anchor,)).fetchall()
    if validate:
        for a,h,tail,packed_details in members or [(anchor,height,last_hash,packed)]:
            validate(a,h,tail,json.loads(packed_details))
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
    with book.write():
        book.db.execute("UPDATE rounds SET state=? WHERE anchor=? AND state IN ('signed','broadcast')",(state,anchor))
        if confirmed:
            book.db.execute("""UPDATE rounds SET state='paid' WHERE state='grouped' AND anchor IN
                (SELECT anchor FROM payout_group_members WHERE payout_anchor=?)""", (anchor,))
    return state


def group_allocation(book, records, commission, header_hash):
    """Accrue every source once, then apply the minimum to their combined balance."""
    if not book.db.in_transaction:
        raise RuntimeError("Group allocation requires a ledger transaction")
    gross = 0
    for anchor,height,last_hash,packed,state,txdata in records:
        amounts,charges = commission.distribute(book,anchor,json.loads(packed),allocate)
        book.db.executemany("INSERT INTO commission_charges VALUES(?,?,?,?,?,?,?)",charges)
        fee = sum(row[5] for row in charges)
        amounts[commission.recipient] = amounts.get(commission.recipient,0)-fee
        book.db.executemany("INSERT INTO miner_credits(earned_round,address,atoms) VALUES(?,?,?)",
                           [(anchor,a,n) for a,n in amounts.items() if n])
        gross += fee
    leader,height,*_ = records[-1]
    payments = book.payable_miners(leader,height,{},header_hash)
    if gross:
        payments[commission.recipient] = payments.get(commission.recipient,0)+gross
    return payments,gross


def process_local_group(book,port,wallet,commission,validate,records,split_on=()):
    """One durable payment group covers many mature rounds without parallel input reuse."""
    if not 1 < len(records) <= MAX_GROUP_ROUNDS or commission is None:
        raise ValueError("Invalid native round group")
    leader,height,last_hash,packed,_,_ = records[-1]
    lock_query = "SELECT 1 FROM rounds WHERE state IN ('signed','broadcast','grouped') LIMIT 1"
    def unchanged():
        if book.db.execute(lock_query).fetchone():
            return False
        return all(book.db.execute("SELECT height,last_hash,details,state,txs FROM rounds WHERE anchor=?",
            (row[0],)).fetchone() == row[1:] for row in records)
    def header_hash(h):
        return rpc(port,"get_block_header_by_height",{"height":h})["block_header"]["hash"]
    def validate_sources():
        for a,h,tail,details,state,txdata in records:
            if state != "confirmed" or header_hash(h) != tail:
                raise ValueError("Native payout source changed")
            if validate:
                validate(a,h,tail,json.loads(details))
    validate_sources()
    with book.write():
        if not unchanged():
            return None
        book.db.execute("SAVEPOINT preview_group")
        amounts,gross = group_allocation(book,records,commission,header_hash)
        book.db.execute("ROLLBACK TO preview_group")
        book.db.execute("RELEASE preview_group")
    try:
        saved = prepare_payout(wallet,amounts,commission.recipient,gross)
    except split_on as exc:
        # The preview was rolled back and no signed journal exists here.
        # Errors after the journal commit must NEVER enter this branch.
        raise UnsignedGroupTooLarge(exc) from exc
    # Signing can take time. Recheck all chain/ownership/maturity invariants before journal commit.
    validate_sources()
    with book.write():
        if not unchanged():
            return None
        if group_allocation(book,records,commission,header_hash) != (amounts,gross):
            raise RuntimeError("Native group allocation changed before commit")
        for a,*_ in records:
            book.db.execute("INSERT INTO payout_group_members VALUES(?,?)",(a,leader))
            if a == leader:
                book.db.execute("UPDATE rounds SET state='signed',txs=? WHERE anchor=?",(json.dumps(saved),a))
            else:
                reference=json.dumps(dict(format=GROUP_MEMBER_FORMAT,leader=leader))
                book.db.execute("UPDATE rounds SET state='grouped',txs=? WHERE anchor=?",(reference,a))
    # Reuse the original journal and the existing per-part before-relay persistence.
    record=book.db.execute("SELECT anchor,height,last_hash,details,state,txs FROM rounds WHERE anchor=?",(leader,)).fetchone()
    return process_local_round(book,port,wallet,commission,None,record)


def settle(book, port, wallet, maturity=60, validate_round=None, commission=None,local_wallet=False,
           group_rounds=1, max_height=None, split_on=(), adaptive=None):
    """Persist signed metadata before relay. Repeated submission carries the same transaction hash."""
    tip = rpc(port, "get_info")["height"] - 1
    if type(group_rounds) is not int or not 1 <= group_rounds <= MAX_GROUP_ROUNDS:
        raise ValueError("Invalid native round group limit")
    results = []
    adaptive = adaptive if adaptive is not None else {}
    pending = """SELECT anchor,height,last_hash,details,state,txs FROM rounds
                 WHERE state IN ('confirmed','signed','broadcast')
                 ORDER BY CASE WHEN ? AND state IN ('signed','broadcast') THEN 0 ELSE 1 END, height"""
    records=book.db.execute(pending,(local_wallet,)).fetchall()
    for anchor,height,last_hash,packed,state,txdata in records:
        if state=='confirmed' and max_height is not None and height>max_height:
            continue
        if tip - height + 1 < maturity:
            continue
        if rpc(port,"get_block_header_by_height",{"height":height})["block_header"]["hash"] != last_hash:
            # A deep reorg can be reversed. A changed block never authorizes a replacement payment.
            continue
        if local_wallet:
            # A grouping journal always blocks other signing, even if its canonical source reorged.
            if state == 'confirmed' and group_rounds > 1:
                if book.db.execute("SELECT 1 FROM rounds WHERE state IN ('signed','broadcast','grouped') LIMIT 1").fetchone():
                    break
                candidates=book.db.execute("""SELECT anchor,height,last_hash,details,state,txs FROM rounds
                    WHERE state='confirmed' AND height<=? ORDER BY height LIMIT ?""",
                    (min(tip-maturity+1,max_height) if max_height is not None else tip-maturity+1,
                     group_rounds)).fetchall()
                eligible=[]
                for row in candidates:
                    if rpc(port,"get_block_header_by_height",{"height":row[1]})["block_header"]["hash"] == row[2]:
                        eligible.append(row)
                if len(eligible)>1:
                    first_anchor=eligible[0][0]
                    prior=adaptive.pop("prior_retry_hint",None)
                    if (split_on and isinstance(prior,dict)
                            and prior.get("anchor")==first_anchor
                            and type(prior.get("limit")) is int
                            and 1<=prior["limit"]<len(eligible)):
                        eligible=eligible[:prior["limit"]]
                    adaptive["candidate_count"]=len(eligible)
                    adaptive["attempts"]=[]
                    started=time.monotonic()
                    while len(eligible)>1:
                        size=len(eligible)
                        adaptive["attempts"].append({"rounds":size,"phase":"unsigned_prepare"})
                        try:
                            new_state=process_local_group(book,port,wallet,commission,validate_round,eligible,split_on)
                        except UnsignedGroupTooLarge as exc:
                            reason=getattr(exc.cause,"reason_code","input_selection_failed")
                            adaptive["attempts"][-1].update(result="insufficient_spendable_outputs",reason=reason)
                            limit=max(1,size//2)
                            adaptive["retry_hint"]={"anchor":first_anchor,"limit":limit}
                            eligible=eligible[:limit]
                            # Bound each cycle. The next cycle can resume with the smaller
                            # prefix; never discard, skip or re-sign a persisted journal.
                            if time.monotonic()-started>=ADAPTIVE_BUDGET_SECONDS:
                                raise exc.cause from exc
                            continue
                        adaptive["attempts"][-1]["result"]=new_state or "deferred"
                        if new_state is not None:
                            adaptive.pop("retry_hint",None)
                            results.extend((row[1],new_state if row[0]==eligible[-1][0] or new_state=='paid' else 'grouped')
                                           for row in eligible)
                        break
                    else:
                        # Oldest canonical mature round only, never a later cheaper round.
                        adaptive["attempts"].append({"rounds":1,"phase":"unsigned_prepare"})
                        try:
                            new_state=process_local_round(book,port,wallet,commission,validate_round,eligible[0])
                        except split_on as exc:
                            # No further reduction is possible. If a journal was committed
                            # by the single-round path it remains authoritative on retry.
                            adaptive["attempts"][-1].update(result="deferred",reason=getattr(exc,"reason_code","input_selection_failed"))
                            raise
                        adaptive["attempts"][-1]["result"]=new_state or "deferred"
                        if new_state is not None:
                            adaptive.pop("retry_hint",None)
                            results.append((eligible[0][1],new_state))
                    break
            new_state=process_local_round(book,port,wallet,commission,validate_round,
                                         (anchor,height,last_hash,packed,state,txdata))
            if new_state is not None:results.append((height,new_state))
            if new_state!="paid":break
            continue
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
