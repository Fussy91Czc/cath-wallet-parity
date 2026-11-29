"""Deterministic regression tests for the CATH miner payment threshold, in atoms."""
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch
import hashlib
import json
import sys

sys.path[:0] = [str(Path(__file__).resolve().parents[1] / name) for name in ("klienti/pool", "klienti")]
from accounting import ALGORITHMS, Accounting, MINER_PAYOUT_ATOMS, settle
from commission import Commission

ATOM_SCALE = 100_000_000
LIMIT = 20 * ATOM_SCALE
assert MINER_PAYOUT_ATOMS == LIMIT


def digest(text):
    return hashlib.sha256(text.encode()).hexdigest()


class TestWallet:
    def __init__(self):
        self.prepared = []
        self.network = {}
        self.fail_next_sign = False
        self.fail_next_relay = False

    def prepare(self, destinations, recipient, fee):
        if self.fail_next_sign:
            self.fail_next_sign = False
            raise RuntimeError("test signing failure")
        assert len(destinations) <= 15
        self.prepared.append((destinations, recipient, fee))
        return {"format":"cath-native-raw-v1","signed":[[digest(str(len(self.prepared))),"private-test"]]}

    def transaction_state(self, tx):
        return self.network.get(tx, "unknown")

    def relay(self, tx, raw):
        assert tx not in self.network
        self.network[tx] = "pending"
        if self.fail_next_relay:
            self.fail_next_relay = False
            raise OSError("test failure after relay")


def run():
    with TemporaryDirectory() as directory:
        db = Path(directory) / "ledger.sqlite3"
        wallet = TestWallet()
        canonical = {}
        fee_policy = Commission("founder", "test")
        def add_round(height, gross_rewards, miners, solos):
            anchor = digest("anchor"+str(height))
            packed = {}
            for lane, reward, miner, solo in zip(ALGORITHMS, gross_rewards, miners, solos, strict=True):
                ident = digest(anchor + lane)
                assert book.accept(anchor, lane, miner, ident, 2**256-1,
                                   SimpleNamespace(nonce=1, extra_nonce="a"), True, 0, solo=solo)
                packed[lane] = {"reward":reward}
            canonical[height] = digest(str(height))
            book.db.execute("INSERT INTO rounds(anchor,height,last_hash,details) VALUES(?,?,?,?)",
                            (anchor,height,canonical[height],json.dumps(packed)))
            return anchor

        def node(port, method, params=None):
            if method == "get_info":
                return {"height":1000}
            return {"block_header":{"hash":canonical[params["height"]]}}

        def tick():
            with patch("accounting.rpc", node):
                return settle(book,1,wallet,commission=fee_policy,local_wallet=True)

        def unpaid(addr):
            return book.db.execute("SELECT COALESCE(SUM(atoms),0) FROM miner_credits "
                                   "WHERE address=? AND payout_round IS NULL",(addr,)).fetchone()[0]

        book = Accounting(db)
        try:
            # Each miner is below 20. The founder also mines and receives only the fee.
            r1=add_round(3,(10*ATOM_SCALE,10*ATOM_SCALE,10*ATOM_SCALE),("a","founder","b"),(False,True,True))
            wallet.fail_next_sign = True
            try:tick()
            except RuntimeError as e:assert str(e)=="test signing failure"
            else:raise AssertionError("Test signing should fail once")
            assert unpaid("a")==0 and book.db.execute("SELECT COUNT(*) FROM commission_charges").fetchone()[0]==0
            wallet.fail_next_relay=True
            try:tick()
            except OSError:pass
            else:raise AssertionError("Test relay should fail once")
            first=dict(wallet.prepared[0][0])
            assert first=={"founder":50_000_000}
            assert unpaid("a")==990_000_000 and unpaid("founder")==980_000_000
            assert unpaid("b")==980_000_000
            book.db.close()
            book=Accounting(db)
            tick()
            assert len(wallet.prepared)==len(wallet.network)==1
            wallet.network={tx:"confirmed" for tx in wallet.network}
            tick()
            # One atom short, exactly 20 and one atom above. All use prior credits.
            def gross_for_net(net,rate):
                near = net * 10_000 // (10_000-rate)
                for gross in range(near-2,near+3):
                    if gross-gross*rate//10000==net:return gross
                raise AssertionError(net)
            r2=add_round(6,(gross_for_net(LIMIT-1-unpaid("a"),200),
                            gross_for_net(LIMIT-unpaid("b"),100),
                            gross_for_net(LIMIT+1-unpaid("founder"),100)),
                         ("a","b","founder"),(True,False,False))
            tick()
            pay,_,fee=wallet.prepared[1]
            assert pay=={"b":LIMIT,"founder":LIMIT+1+fee}
            assert unpaid("a")==LIMIT-1 and unpaid("b")==0 and unpaid("founder")==0
            assert book.db.execute("SELECT COUNT(*) FROM miner_credits WHERE payout_round=?",(r2,)).fetchone()[0]==4
            wallet.network={tx:"confirmed" for tx in wallet.network}
            tick()
            # An orphaned credit is preserved, but not spendable while its source is off-chain.
            canonical[3]=digest("other branch")
            r3=add_round(9,(1,ATOM_SCALE,ATOM_SCALE),("a","c","c"),(False,False,True))
            tick()
            assert "a" not in wallet.prepared[2][0] and unpaid("a")==LIMIT
            canonical[3]=digest("3")
            wallet.network={tx:"confirmed" for tx in wallet.network}
            tick()
            # Later round triggers the now-canonical credit even with no new work by a.
            add_round(12,(ATOM_SCALE,ATOM_SCALE,ATOM_SCALE),("c","c","c"),(True,True,False))
            tick()
            assert wallet.prepared[3][0]["a"]==LIMIT and unpaid("a")==0
            wallet.network={tx:"confirmed" for tx in wallet.network}; tick(); tick()
            assert len(wallet.prepared)==len(wallet.network)==4
            # Existing paid 1.1.0 rounds are not credited a second time during upgrade.
            count=book.db.execute("SELECT COUNT(*) FROM miner_credits").fetchone()[0]
            old=add_round(15,(ATOM_SCALE,ATOM_SCALE,ATOM_SCALE),("a","b","founder"),(False,False,False))
            book.db.execute("UPDATE rounds SET state='paid',txs=? WHERE anchor=?",('{"format":"cath-native-raw-v1","signed":[]}',old))
            tick()
            assert book.db.execute("SELECT COUNT(*) FROM miner_credits").fetchone()[0]==count
            # More claimants than one native transaction can carry; interrupt between parts.
            many=[f"miner-{i:02}" for i in range(30)]
            last=add_round(18,(300*ATOM_SCALE,300*ATOM_SCALE,300*ATOM_SCALE),
                           (many[0],)*3,(False,False,False))
            for lane in ALGORITHMS:
                for addr in many[1:]:
                    ident=digest(last+lane+addr)
                    book.accept(last,lane,addr,ident,2**256-1,SimpleNamespace(nonce=1,extra_nonce=ident[:16]),False,0)
            previous=len(wallet.prepared)
            tick();tick()
            for _ in range(3):
                book.db.close();book=Accounting(db)
                wallet.network={tx:"confirmed" for tx in wallet.network}
                tick()
            tick()
            batches=wallet.prepared[previous:]
            assert len(batches)==3 and all(len(dest)<=15 for dest,_,fee in batches)
            assert sum(fee for _,_,fee in batches)==9*ATOM_SCALE
            miners=[(addr,amt) for dest,_,fee in batches for addr,amt in dest.items() if addr!="founder"]
            assert sorted(miners)==[(addr,2_970_000_000) for addr in many]
            assert book.db.execute("SELECT state FROM rounds WHERE anchor=?",(last,)).fetchone()==("paid",)
            return dict(limit_atoms=LIMIT,below_atoms=LIMIT-1,at_atoms=LIMIT,above_atoms=LIMIT+1,
                        commission_only_atoms=first["founder"],simultaneous_founder_and_miner=True,
                        durable_after_reopen=True,shared_and_solo_combined=True,orphan_excluded=True,
                        preserved_paid_rounds=True,failures_retried_without_duplicates=True,
                        many_miners=len(many),large_batch_transactions=len(batches))
        finally:
            book.db.close()


if __name__ == "__main__":
    print(json.dumps(run(),sort_keys=True))
