"""Offline regressions for partial rounds and durable adaptive payout grouping."""
import sys,json,tempfile
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch
ROOT=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(ROOT/x) for x in ("klienti/pool","klienti","owner",".","qa")]
from accounting import Accounting,settle,MINER_PAYOUT_ATOMS
from commission import Commission
from native_payments import NativeSpendableOutputsUnavailable
from cath_payout import Worker,InvalidPayment
from timeout_rounds import TimeoutRounds,lanes
from minimum import TestWallet,digest
from cath_networks import NETWORKS
checks=[]
def check(name,ok):
 if not ok:raise AssertionError(name)
 checks.append(name);print("PASS",name)
with tempfile.TemporaryDirectory() as d:
 d=Path(d);book=Accounting(d/"ledger")
 wallet=TestWallet();fee=Commission("founder","fixture")
 # Native two-member and three-member round accounting uses the exact
 # included lane list. Only actual winning shares get SOLO treatment.
 for h,algs in [(3,("sha256d","scrypt","randomx")),(5,("sha256d","randomx")),(7,("scrypt","randomx")),(10,("sha256d","scrypt","randomx"))]:
  anchor=digest(str(h));details={}
  for lane in algs:
   book.accept(anchor,lane,"miner",digest(anchor+lane),2**256-1,SimpleNamespace(nonce=1,extra_nonce="a"),True,0,solo=True)
   details[lane]={"reward":200*10**8}
  book.db.execute("INSERT INTO rounds(anchor,height,last_hash,details) VALUES(?,?,?,?)",(anchor,h,anchor,json.dumps(details)))
 def node(port,method,params=None):
  return {"height":500} if method=="get_info" else {"block_header":{"hash":digest(str(params["height"]))}}
 original=wallet.prepare
 attempts=[]
 def prepare(amounts,recipient,gross):
  attempts.append(sum(amounts.values()))
  if len(attempts)==1:raise NativeSpendableOutputsUnavailable()
  return original(amounts,recipient,gross)
 wallet.prepare=prepare
 adaptive={}
 with patch("accounting.rpc",node):
  settle(book,1,wallet,commission=fee,local_wallet=True,group_rounds=32,split_on=(NativeSpendableOutputsUnavailable,),adaptive=adaptive)
 check("failed unsigned batch shrinks 4 to 2 before signing",[x["rounds"] for x in adaptive["attempts"]]==[4,2])
 check("only one real mock journal prepared",len(wallet.prepared)==1 and len(wallet.network)==1)
 rows=book.db.execute("SELECT height,state,txs FROM rounds ORDER BY height").fetchall()
 check("partial round is durably linked to its group",rows[0][1]=="grouped" and rows[1][1]=="broadcast" and rows[2][1]==rows[3][1]=="confirmed")
 journal=rows[1][2]
 check("minimum remains exactly 20 CATH",MINER_PAYOUT_ATOMS==20*10**8)
 book.db.close();book=Accounting(d/"ledger")
 with patch("accounting.rpc",node):
  settle(book,1,wallet,commission=fee,local_wallet=True,group_rounds=32,split_on=(NativeSpendableOutputsUnavailable,))
 check("restart does not regenerate original payment",len(wallet.prepared)==1 and book.db.execute("SELECT txs FROM rounds WHERE height=5").fetchone()[0]==journal)
 wallet.network={k:"confirmed" for k in wallet.network}
 with patch("accounting.rpc",node):
  settle(book,1,wallet,commission=fee,local_wallet=True,group_rounds=32,split_on=(NativeSpendableOutputsUnavailable,))
 check("group members become paid together",book.db.execute("SELECT count(*) FROM rounds WHERE height<=5 AND state='paid'").fetchone()==(2,))
 wallet.network={k:"confirmed" for k in wallet.network}
 with patch("accounting.rpc",node):
  for _ in range(3):settle(book,1,wallet,commission=fee,local_wallet=True,group_rounds=32,split_on=(NativeSpendableOutputsUnavailable,))
 check("all original rounds settled once",book.db.execute("SELECT count(*) FROM rounds WHERE state='paid'").fetchone()==(4,) and len(wallet.prepared)==2)
 check("fees are charged once for all ten winning lanes",book.db.execute("SELECT count(*) FROM commission_charges").fetchone()==(10,))
 check("all fees use original SOLO rate",book.db.execute("SELECT count(*) FROM commission_charges WHERE rate_bps<>200").fetchone()==(0,))
 book.db.close()
# The payout-side validation must check the real two-block native export
# independently at both replicas, not infer a third block.
w=object.__new__(Worker);w.nodes=(1,2);w.network=NETWORKS["mainnet"];w.chain_tip=lambda:500
anchor=digest("parent");h1=digest("lane1");h2=digest("lane2")
detail={"sha256d":{"height":300,"hash":h1,"reward":200*10**8},"randomx":{"height":301,"hash":h2,"reward":200*10**8}}
api=SimpleNamespace(call=lambda method,txid:{"transfer":{"type":"block","txid":txid,"height":int(txid),"amount":200*10**8}})
def read(port,method,params=None,timeout=None):
 if method=="get_cath_round":return {"blocks":["01","02"],"next_height":302,"last_block":h2}
 height=params["height"];head={"height":height,"hash":h1 if height==300 else h2,"prev_hash":anchor if height==300 else h1,"htp_algorithm":"sha256d" if height==300 else "randomx"}
 return {"block_header":head,"miner_tx_hash":str(height),"json":json.dumps({"miner_tx":{"vin":[{"gen":{"height":height}}],"vout":[{"amount":200*10**8}]}})}
with patch("cath_payout.rpc",read):w.validate_round(api,anchor,301,h2,detail)
check("two-block round validated against both replica exports",True)
def mismatched(port,method,params=None,timeout=None):
 r=read(port,method,params,timeout)
 if port==2 and method=="get_cath_round":r["next_height"]=303
 return r
try:
 with patch("cath_payout.rpc",mismatched):w.validate_round(api,anchor,301,h2,detail)
except InvalidPayment:check("incorrect partial round boundary rejected",True)
else:raise AssertionError("incorrect round admitted")
print(json.dumps({"checks_passed":len(checks),"checks":checks,"mock_payments_only":True}))
