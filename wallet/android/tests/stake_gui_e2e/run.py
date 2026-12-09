"""Actual Qt staking UI + two native LAB3 nodes, with only disposable keys."""
import argparse,hashlib,json,os,secrets,shutil,signal,subprocess,sys,tempfile,time
from pathlib import Path
from contextlib import ExitStack
from unittest.mock import patch
GENESIS="667532a5e5856a2524cd7ad3b12569e70b56cfbbfed6a9743809c3dfd10091c6"
UNIT=100000000
FEE=10000000
def require(v,label):
    if not v:raise RuntimeError(label)
def until(fn,seconds,label):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        v=fn()
        if v:return v
        time.sleep(.15)
    raise RuntimeError(label)
def display(n):return f"{n//UNIT}.{n%UNIT:08d}"
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def stop(p):
    try:os.killpg(p.pid,signal.SIGTERM)
    except ProcessLookupError:return
    time.sleep(.25)
    try:os.killpg(p.pid,signal.SIGKILL)
    except ProcessLookupError:pass
def run(n):
    from staking_e2e import new_wallet
    from rpc_test_tools import loopback_ports
    from pq_payments import pool,transaction,accept
    from sync_cath import rpc
    for role in ("a","b"):
        info=n.start(role)
        require(info["height"]==1 and info["cath_staking_activation_height"]==61,"isolated rehearsal identity")
    a=n.args;root=n.work;data=root/"gui-data"
    wd=data/"CATH-LAB3"/"CATH Migration Rehearsal"/"native-mainnet"
    queue=wd/"pq-stake-pending.json"
    password=secrets.token_urlsafe(32);recovery=b""
    phases={}
    def gui(phase,expected=0):
        env=dict(os.environ,HOME=str(root),XDG_DATA_HOME=str(data),XDG_CONFIG_HOME=str(root/"gui-config"),
                 XDG_CACHE_HOME=str(root/"gui-cache"),QT_QPA_PLATFORM="offscreen",QT_QUICK_BACKEND="software",
                 LANG="C.UTF-8",LC_ALL="C.UTF-8",LD_PRELOAD=f"{a.driver}:{n.clock_so}",
                 CATH_QA_STAKE_DIR=str(root),CATH_QA_STAKE_PHASE=phase,CATH_QA_STAKE_EXPECTED_BALANCE=display(expected))
        r,w=os.pipe()
        with os.fdopen(w,"wb") as f:f.write(password.encode())
        env["CATH_QA_STAKE_PASSWORD_FD"]=str(r);fds=[r];out=None
        if phase=="setup":
            out,wr=os.pipe();fds.append(wr);env["CATH_QA_STAKE_RECOVERY_OUT_FD"]=str(wr)
        elif phase in ("bind","withdraw"):
            rd,wr=os.pipe()
            with os.fdopen(wr,"wb") as f:f.write(recovery)
            fds.append(rd);env["CATH_QA_STAKE_RECOVERY_IN_FD"]=str(rd)
        with (root/(phase+".log")).open("wb") as log:
            p=subprocess.Popen([a.gui,"--lab3-node",str(n.ports["a"][1])],cwd=a.gui.parent,env=env,pass_fds=tuple(fds),
                               stdin=subprocess.DEVNULL,stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
        for fd in fds:os.close(fd)
        return p,out
    def report(phase):
        rows=[l for l in (root/(phase+".log")).read_text(errors="replace").splitlines()
              if l.startswith(("STAKE-QA ","stake preview timeout","binding stopped at","scan result"))]
        phases[phase]=rows
        print(phase,json.dumps(rows,ensure_ascii=False),flush=True)
    def finish(p,phase,code=0,timeout=160):
        try:require(p.wait(timeout=timeout)==code,"GUI phase failed: "+phase)
        finally:stop(p);report(phase)
    def mine_until(height):
        while n.report_tip("a").height-1<height:n.mine("a")
    def position(role,opening):
        return rpc(n.ports[role][1],"get_lkct_stake",opening)
    def terms(p):return {k:p[k] for k in ("principal_atomic","agreed_reward_atomic","opened_height","opened_at","unlock_at","term_days","classical_owner")}
    def exact_confirm(txid,wire):
        n.mine("a");n.sync("a","b")
        heights=[]
        for role in ("a","b"):
            r=transaction(n,role,txid)
            require(r and not r["in_pool"] and (r["as_hex"] or r["pruned_as_hex"]+r["prunable_as_hex"])==wire,"native exact-wire confirmation")
            heights.append(r["block_height"])
        require(heights[0]==heights[1],"confirmation heights")
        return heights[0],json.loads(transaction(n,"a",txid)["as_json"])
    def same_position(opening,original,owner,settled,issued):
        for role in ("a","b"):
            row=position(role,opening)
            require(terms(row)==original and row["pq_owner"]==owner and bool(row["settled"])==settled,"stake terms or ownership changed")
            info=rpc(n.ports[role][1],"get_info",{})
            require(int(info.get("lkct_staking_reserved_atomic",0))==(0 if settled else 10*UNIT) and int(info.get("lkct_staking_issued_atomic",0))==issued,"stake accounting")
    with ExitStack() as stack:
        with patch.dict(os.environ,{"LD_PRELOAD":str(n.clock_so)}):
            holder=new_wallet(stack,a.wallet,root,"holder",loopback_ports(1)[0],n.ports["a"][1])
        holder.call("create_wallet",filename="fixture",language="English",password=password)
        address=holder.call("get_address")["address"]
        for _ in range(4):n.mine("a",{"addresses":[address]*3})
        mine_until(138);n.sync("a","b");holder.call("refresh")
        require(holder.call("get_balance")["unlocked_balance"]==1600*UNIT,"fixture funding")
        dep=holder.call("cath_prepare_stake",amount=1000*UNIT,term_days=30)
        require(holder.call("relay_tx",hex=dep["tx_metadata"])["tx_hash"]==dep["tx_hash"],"classical stake relay")
        n.mine("a");n.sync("a","b");holder.call("refresh")
        owned=[x for x in holder.call("cath_stakes")["positions"] if x["deposit_txid"]==dep["tx_hash"]]
        require(len(owned)==1,"one classical stake")
        opening={"txid":dep["tx_hash"],"output_index":owned[0]["output_index"]}
        original=terms(position("a",opening))
        require(int(original["principal_atomic"])==1000*UNIT and int(original["agreed_reward_atomic"])==10*UNIT,"fixture terms")
        mine_until(242);n.sync("a","b");holder.call("refresh")
        unlocked=holder.call("get_balance")["unlocked_balance"]
        holder.call("store");holder.call("close_wallet")
        wd.mkdir(parents=True,mode=0o700)
        for suffix in ("",".keys"):shutil.copy2(root/"holder"/("fixture"+suffix),wd/("cath"+suffix))
        print("PASS genuine classical stake created before PQ activation",flush=True)
        p,fd=gui("setup")
        try:finish(p,"setup",timeout=120)
        finally:
            with os.fdopen(fd,"rb") as f:recovery=f.read(79)
        require(len(recovery)==78,"recovery pipe")
        owner=json.loads((root/"owner.json").read_text())["owner"]
        require(len(owner)==64,"registered public owner")
        # Fund the independent fee outpoint via the already-tested native sweep.
        # This is not a GUI migration test; the setup and both stake actions are real GUI actions.
        holder.call("open_wallet",filename="fixture",password=password);holder.call("refresh")
        sweep=holder.call("cath_prepare_pq_sweep",owner=owner,genesis=GENESIS,account_index=0,max_source_atoms=str(unlocked),max_fee_atoms=str(UNIT))
        require(accept(n,"a",sweep["tx_blob"])==sweep["tx_hash"],"fee source submission")
        exact_confirm(sweep["tx_hash"],sweep["tx_blob"])
        source=rpc(n.ports["a"][1],"get_cath_pq_stake_fee_source",{"txid":sweep["tx_hash"],"output_index":0})
        require(source["found"] and source["owner"]==owner and source["amount"]>FEE,"independent fee output")
        change=source["amount"]-FEE
        holder.call("refresh");require(holder.call("get_balance")["balance"]==0,"legacy balance fully converted")
        holder.call("close_wallet")
        print("PASS separate PQ fee source funded",flush=True)
        p,_=gui("bind",change);finish(p,"bind",42,timeout=200)
        saved=json.loads(queue.read_text());crash=json.loads((root/"before-crash.json").read_text())
        bid=saved["txid"];bwire=saved["wire"]
        require(bid==crash["txid"] and hashlib.sha256(bytes.fromhex(bwire)).hexdigest()==crash["wire_sha256"] and saved["review"]["binding"],"durable v7 receipt")
        for role in ("a","b"):require(bid not in pool(n,role) and not transaction(n,role,bid),"crash did not relay")
        print("PASS crash before broadcast, both node pools empty",flush=True)
        p,_=gui("resume",change)
        try:
            until(lambda:p.poll() is not None or (root/"resume-ready.json").exists(),100,"resume not ready")
            require(p.poll() is None,"resume failed before explicit retry")
            time.sleep(.7);require(bid not in pool(n,"a"),"unexpected automatic retry")
            (root/"resume-go").touch()
            until(lambda:p.poll() is not None or bid in pool(n,"a"),100,"binding not submitted")
            require(p.poll() is None and bid in pool(n,"a"),"resume did not submit")
            bheight,decoded=exact_confirm(bid,bwire)
            require(decoded["version"]==7 and len(decoded["vout"])==1 and decoded["vout"][0]["amount"]==change,"binding fee change")
            same_position(opening,original,owner,False,0)
            (root/"binding-confirmed").touch()
            finish(p,"resume",timeout=200)
        except Exception:
            stop(p);report("resume");raise
        require(not queue.exists() and (wd/("pq-stake-"+bid+".json")).is_file(),"binding archive")
        print("PASS binding confirmed on two nodes without changing stake terms",flush=True)
        n.set_clock(n.clock+31*86400)
        for _ in range(36):n.mine("a")
        n.sync("a","b")
        require(position("a",opening)["reward_claimable"],"mature original stake")
        p,_=gui("withdraw",change+1009*UNIT+90000000)
        try:
            until(lambda:p.poll() is not None or queue.is_file(),130,"withdrawal not persisted")
            require(p.poll() is None and queue.is_file(),"withdrawal phase failed")
            payout=json.loads(queue.read_text());pid=payout["txid"];pwire=payout["wire"]
            require(not payout["review"]["binding"] and payout["review"]["mature"] and bytes.fromhex(pwire)[0]==8,"v8 signed journal")
            until(lambda:p.poll() is not None or pid in pool(n,"a"),100,"withdrawal not submitted")
            require(p.poll() is None and pid in pool(n,"a"),"withdrawal phase failed")
            pheight,decoded=exact_confirm(pid,pwire)
            require(decoded["version"]==8 and len(decoded["vout"])==1 and decoded["vout"][0]["amount"]==1009*UNIT+90000000,"exact matured withdrawal")
            same_position(opening,original,owner,True,10*UNIT)
            (root/"withdraw-confirmed").touch()
            finish(p,"withdraw",timeout=160)
        except Exception:
            stop(p);report("withdraw");raise
        require(not queue.exists() and (wd/("pq-stake-"+pid+".json")).is_file(),"withdrawal archive")
        print("PASS actual GUI withdrawal and two-node accounting",flush=True)
        result={"isolated":True,"ledger_count":2,"original_terms":original,"deposit":opening,"owner":owner,
                "fee_source_atoms":source["amount"],"binding_fee_atoms":FEE,"binding_change_atoms":change,
                "binding_txid":bid,"binding_height":bheight,"binding_wire_sha256":crash["wire_sha256"],
                "no_broadcast_before_crash":True,"exact_restart_wire":True,"withdrawal_txid":pid,"withdrawal_height":pheight,
                "withdrawal_atoms":1009*UNIT+90000000,"withdrawal_fee_atoms":FEE,"final_pq_balance_atoms":change+1009*UNIT+90000000,
                "gui_checks":sum(l.endswith(" PASS") for lines in phases.values() for l in lines),"phases":phases,
                "gui_sha256":sha(a.gui),"daemon_sha256":sha(a.daemon),"rpc_sha256":sha(a.wallet)}
        a.receipt.write_text(json.dumps(result,indent=2)+"\n")
        print(json.dumps(result),flush=True)
def main():
    p=argparse.ArgumentParser(description=__doc__)
    for x in ("native","daemon","wallet","qa-root","gui","driver","receipt"):p.add_argument("--"+x,type=Path,required=True)
    p.add_argument("--inside",type=Path)
    a=p.parse_args()
    if not a.inside:
        with tempfile.TemporaryDirectory(prefix="cath-stake-gui-") as work:
            subprocess.run(["unshare","-Urn",sys.executable,"-B",str(Path(__file__).resolve()),*sys.argv[1:],"--inside",work],
                           env=dict(os.environ,HOME=work,PYTHONDONTWRITEBYTECODE="1"),check=True)
        return
    subprocess.run(["ip","link","set","lo","up"],check=True)
    require([v["ifname"] for v in json.loads(subprocess.check_output(["ip","-j","addr"]))]==["lo"],"isolated loopback")
    require(not subprocess.check_output(["ip","route","show","default"]).strip(),"no external route")
    sys.path[:0]=list(map(str,[a.native/"tests/cath_pq_ledger_lab",a.qa_root/"qa",a.qa_root/"klienti",a.qa_root/"klienti/pool"]))
    from two_nodes import Nodes
    a.genesis=GENESIS;n=Nodes(a,a.inside)
    try:run(n)
    finally:n.finish()
if __name__=="__main__":main()
