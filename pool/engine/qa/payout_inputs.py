"""A pending payout reserves the whole signing queue, including after a process restart."""
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch
import json
import sys

root = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(root / p) for p in ('klienti/pool','klienti','owner','.')]
from minimum import Accounting, ALGORITHMS, Commission, TestWallet, digest, settle
from native_payments import LocalPayoutWallet

with TemporaryDirectory() as d:
    ledger = Path(d)/'book.db'
    book=Accounting(ledger)
    for height in (3,6,9):
        anchor=digest(str(height)); info={}
        for lane in ALGORITHMS:
            ident=digest(anchor+lane)
            book.accept(anchor,lane,'miner',ident,2**256-1,SimpleNamespace(nonce=1,extra_nonce=''),True,0)
            info[lane]={'reward':200*10**8}
        book.db.execute('insert into rounds(anchor,height,last_hash,details) values(?,?,?,?)',
                        (anchor,height,anchor,json.dumps(info)))
    wallet=TestWallet()
    import sqlite3
    class SignatureProbe:
        def __init__(self, wallet):
            self.wallet=wallet
        def __call__(self, destinations, operator, fee):
            with sqlite3.connect(ledger,timeout=0.1) as writer:
                writer.execute("INSERT OR REPLACE INTO observations VALUES(1234,1,0,0,0)")
            return self.wallet(destinations,operator,fee)
    wallet.prepare=SignatureProbe(wallet.prepare)
    def rpc(port,method,params=None):
        return {'height':500} if method=='get_info' else {'block_header':{'hash':digest(str(params['height']))}}
    def tick():
        with patch('accounting.rpc',rpc):
            settle(book,1,wallet,commission=Commission('founder','mock'),local_wallet=True)
    tick(); assert len(wallet.prepared)==1
    book.db.close();book=Accounting(ledger);tick();assert len(wallet.prepared)==1
    for n in (2,3):
        wallet.network={h:'confirmed' for h in wallet.network}
        tick();tick(); assert len(wallet.prepared)==n
    wallet.network={h:'confirmed' for h in wallet.network};tick();tick()
    assert book.db.execute("select count(*) from rounds where state='paid'").fetchone()==(3,)
    assert len(wallet.network)==3
    book.db.close()
w=object.__new__(LocalPayoutWallet);w.nodes=(1,2)
for states, expected in [([('confirmed',(10,'a')),('confirmed',(10,'a'))],'confirmed'),
        ([('confirmed',(10,'a')),('unknown',None)],'pending'),
        ([('confirmed',(10,'a')),('confirmed',(11,'b'))],'pending'),
        ([('unknown',None),('pending',None)],'pending'),
        ([('unknown',None),('unknown',None)],'unknown')]:
    w.payment_location=lambda tx,p:states[p-1]
    assert w.transaction_state('x')==expected
for second in (0,1,2):
    w.spent_states=lambda images,p:[second if p==2 else 0]*len(images)
    try: w.require_unspent(['aa'])
    except RuntimeError: assert second!=0
    else: assert second==0
try:w.require_unspent(['aa','aa'])
except RuntimeError: pass
else: raise AssertionError('duplicate inputs accepted')
print('Serial settlement, restart, split confirmation, spent and mempool inputs: OK')
