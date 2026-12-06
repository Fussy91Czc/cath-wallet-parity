"""CATH local replica mempool relay, independent of mining and payouts.

The native read-only helper returns only broadcast-eligible public tx IDs.
The original signed bytes are fetched via local RPC and independently
validated by the receiving native node. No wallet access or consensus changes.
"""
from pathlib import Path
from http.client import HTTPConnection
from contextlib import closing
from collections import OrderedDict
import tempfile
import argparse,fcntl,hashlib,json,os,re,signal,subprocess,sys,time

HASH=re.compile(r"[0-9a-f]{64}")
HEX=re.compile(r"(?:[0-9a-f]{2})+")
MAX_RESPONSE=16*1024*1024
MAX_BATCH=32
MAX_BYTES=2*1024*1024
GENESIS="699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb"

def require(c,msg):
    if not c:raise RuntimeError(msg)

def digest(p):
    with p.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()

def post(port,path,data):
    with closing(HTTPConnection("127.0.0.1",port,timeout=4)) as c:
        c.request("POST",path,json.dumps(data,separators=(",",":")),{"Content-Type":"application/json"})
        r=c.getresponse()
        require(r.status==200,"local RPC HTTP failure")
        raw=r.read(MAX_RESPONSE+1)
        require(len(raw)<=MAX_RESPONSE,"local RPC response too large")
    obj=json.loads(raw)
    require(isinstance(obj,dict),"invalid local RPC response")
    return obj

def rpc(port,method,params=None):
    v=post(port,"/json_rpc",{"jsonrpc":"2.0","id":1,"method":method,"params":params or {}}).get("result")
    require(isinstance(v,dict) and v.get("status")=="OK","local RPC "+method+" unavailable")
    return v

def pool_ids(port):
    v=post(port,"/get_transaction_pool_hashes",{})
    xs=v.get("tx_hashes",[])
    require(v.get("status")=="OK" and isinstance(xs,list) and len(xs)<=20000 and all(isinstance(x,str) and HASH.fullmatch(x) for x in xs),"invalid pool hashes")
    return set(xs)

def signed_rows(port,ids):
    if not ids:return {}
    v=post(port,"/get_transactions",{"txs_hashes":list(ids),"decode_as_json":False,"prune":False})
    require(v.get("status")=="OK","native transaction query failed")
    rows=v.get("txs",[])
    require(isinstance(rows,list) and len(rows)<=len(ids),"invalid transaction response")
    result={}
    for row in rows:
        key=row.get("tx_hash")
        require(key in ids and key not in result,"unexpected returned transaction identity")
        result[key]=row
    return result

def wire(row):
    x=row.get("as_hex") or (row.get("pruned_as_hex","")+row.get("prunable_as_hex",""))
    if not isinstance(x,str) or not 0<len(x)<=2_000_000 or not HEX.fullmatch(x):return None
    return x

def read_ids(helper,ledger,env=None):
    raw=subprocess.check_output([str(helper),str(ledger)],text=True,timeout=5,env=env)
    require(len(raw)<=4_000_000,"native public projection too large")
    result={}
    for line in raw.splitlines():
        p=line.split()
        require(len(p)==4 and HASH.fullmatch(p[0]) and p[0] not in result,"invalid native public projection")
        recv,weight,fee=map(int,p[1:])
        require(recv>0 and 0<weight<=1_000_000 and fee>0,"invalid public metadata")
        result[p[0]]=recv
    return result

class Relay:
    def __init__(self,helper,ledgers,ports=(39471,39474),genesis=GENESIS,staking=10000,guard=None,helper_env=None):
        self.helper=helper;self.ledgers=ledgers;self.ports=tuple(ports)
        self.genesis=genesis;self.staking=staking;self.guard=guard or (lambda:None)
        self.helper_env=helper_env;self.attempts=OrderedDict()
    def tip(self,port):
        i=rpc(port,"get_info")
        require(i.get("nettype")=="mainnet" and i.get("cath_staking_activation_height")==self.staking and i.get("incoming_connections_count")==i.get("outgoing_connections_count")==0,"unexpected local node profile")
        require(type(i.get("height")) is int and i["height"]>0 and isinstance(i.get("top_block_hash"),str) and HASH.fullmatch(i["top_block_hash"]),"invalid chain tip")
        return (i["height"],i["top_block_hash"])
    def same_tip(self):
        a,b=map(self.tip,self.ports)
        return a if a==b else None
    def public(self,idx):
        return read_ids(self.helper,self.ledgers[idx],self.helper_env)
    def remember(self,key,tip,accepted):
        self.attempts[key]=(time.monotonic(),tip,accepted)
        self.attempts.move_to_end(key)
        while len(self.attempts)>40000:self.attempts.popitem(last=False)
    def run(self):
        self.guard()
        for p in self.ports:
            require(rpc(p,"get_block_header_by_height",{"height":0})["block_header"]["hash"]==self.genesis,"wrong chain genesis")
        tip=self.same_tip()
        report={"same_tip":tip is not None,"height":tip[0] if tip else None,"public_a":0,"public_b":0,"sent_ab":0,"sent_ba":0,"accepted_ab":0,"accepted_ba":0,"rejected":0}
        if tip is None:return report
        snapshots=[self.public(i) for i in (0,1)]
        report.update(public_a=len(snapshots[0]),public_b=len(snapshots[1]))
        for source,target,label in ((0,1,"ab"),(1,0,"ba")):
            dest=self.ports[target];known=pool_ids(dest)
            now=time.monotonic()
            pending=[]
            for txid in snapshots[source]:
                if txid in known:continue
                previous=self.attempts.get((target,txid))
                # Do not keep refreshing the expiry of a previously accepted
                # transaction after it disappears. Only a chain change can
                # justify retrying it; rejected inputs have bounded backoff.
                if previous and ((previous[2] and previous[1]==tip) or now-previous[0]<60):continue
                pending.append(txid)
                if len(pending)>=MAX_BATCH:break
            if not pending:continue
            # Query target too, to avoid replaying an already confirmed TX.
            existing=signed_rows(dest,pending)
            pending=[x for x in pending if x not in existing]
            rows=signed_rows(self.ports[source],pending)
            if self.same_tip()!=tip:break
            # Recheck the exact native public classification just before send.
            eligible=self.public(source)
            total=0
            for txid in pending:
                row=rows.get(txid)
                if txid not in eligible or not row or row.get("in_pool") is not True:continue
                blob=wire(row)
                if blob is None or total+len(blob)//2>MAX_BYTES:continue
                if self.same_tip()!=tip:break
                self.guard()
                total+=len(blob)//2
                report["sent_"+label]+=1
                self.remember((target,txid),tip,False)
                answer=post(dest,"/send_raw_transaction",{"tx_as_hex":blob,"do_not_relay":False,"do_sanity_checks":True})
                if answer.get("status")=="OK":
                    check=signed_rows(dest,[txid]).get(txid)
                    if check and (check.get("in_pool") is True or check.get("in_pool") is False):
                        self.remember((target,txid),tip,True)
                        report["accepted_"+label]+=1
                    else:report["rejected"]+=1
                else:report["rejected"]+=1
        return report


DAEMON_SHA="f599fd7b4aa432a4fde4bee1aaa527810de030724cf2b12f92c92688aee84507"
HELPER_SHA="a2f405743dd2ef058b774c0448feaa1c18e92da150fb419284ec89bd13b7ffcd"

class OperatorGuard:
    def __init__(self,helper,daemon,ledgers,ports):
        self.helper=helper;self.daemon=daemon;self.ledgers=ledgers;self.ports=ports
        self.cached={}
    def __call__(self):
        require(digest(self.helper)==HELPER_SHA and digest(self.daemon)==DAEMON_SHA,"Unreviewed native runtime")
        for idx,(ledger,port) in enumerate(zip(self.ledgers,self.ports,strict=True)):
            require(ledger.resolve()==ledger and (ledger/"data.mdb").is_file(),"Unknown ledger path")
            require(ledger.stat().st_uid==os.getuid(),"Replica must be owned by operator")
            found=[]
            for proc in Path("/proc").iterdir():
                if not proc.name.isdecimal():continue
                try:
                    if proc.stat().st_uid!=os.getuid() or (proc/"exe").resolve()!=self.daemon:continue
                    argv=(proc/"cmdline").read_bytes().rstrip(b"\0").split(b"\0")
                    def arg(flag):
                        return argv[argv.index(flag)+1] if argv.count(flag)==1 else b""
                    if arg(b"--data-dir")!=os.fsencode(ledger.parent) or arg(b"--rpc-bind-port")!=str(port).encode():continue
                    require(b"--offline" in argv and arg(b"--rpc-bind-ip")==b"127.0.0.1" and arg(b"--p2p-bind-ip")==b"127.0.0.1","Replica is not the expected offline loopback node")
                    require(not any(x.startswith((b"--tx-proxy",b"--anonymous-inbound",b"--proxy",b"--config-file",b"--rpc-login")) for x in argv),"Unexpected replica transport options")
                    st=(proc/"exe").stat();identity=(proc.name,st.st_dev,st.st_ino,st.st_size,st.st_mtime_ns)
                    if self.cached.get(idx)!=identity:
                        require(digest(proc/"exe")==DAEMON_SHA,"Wrong running native ABI")
                        self.cached[idx]=identity
                    found.append(proc.name)
                except (FileNotFoundError,PermissionError,ProcessLookupError):continue
            require(len(found)==1,"Exact owned replica not running")
            policy=rpc(port,"get_cath_pq_policy")
            require(policy.get("genesis")==GENESIS and policy.get("schema_version")==2 and policy.get("migration_activation_height")==4657 and policy.get("pq_stake_activation_height")==10000,"Wrong PQ policy")

def serve(config,once=False):
    base=config.lib.parent.parent
    helper=(base/"cath-public-pool-ids").resolve()
    daemon=(config.lib.parent/"bin/cathd").resolve()
    ledgers=[p/"lmdb" for p in config.node_data_dirs]
    require(len(ledgers)==2 and len(set(ledgers))==2,"Two distinct local ledgers required")
    guard=OperatorGuard(helper,daemon,ledgers,config.nodes)
    env=dict(os.environ,LD_LIBRARY_PATH=str(config.lib))
    engine=Relay(helper,ledgers,config.nodes,guard=guard,helper_env=env)
    location=config.directory/"mempool-sync"
    location.mkdir(parents=True,mode=0o700,exist_ok=True)
    require(not location.is_symlink() and location.stat().st_uid==os.getuid(),"Invalid relay state directory")
    stop=False
    def halt(*_):
        nonlocal stop
        stop=True
    for sig in (signal.SIGTERM,signal.SIGINT):signal.signal(sig,halt)
    with (location/"worker.lock").open("a+") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        last=None
        while not stop:
            try:status=engine.run();status["ok"]=True
            except (OSError,ValueError,RuntimeError,subprocess.SubprocessError,KeyError) as e:
                status={"ok":False,"error":type(e).__name__,"detail":str(e)[:160]}
            status["observed_at"]=int(time.time())
            with tempfile.NamedTemporaryFile(mode="w",dir=location,delete=False) as f:
                tmp=Path(f.name);json.dump(status,f);f.write("\n")
            try:os.replace(tmp,location/"status.json")
            finally:tmp.unlink(missing_ok=True)
            fingerprint={k:v for k,v in status.items() if k not in ("observed_at","height")}
            if fingerprint!=last or status.get("sent_ab",0) or status.get("sent_ba",0):
                print(json.dumps(status),flush=True);last=fingerprint
            if once:return int(not status["ok"])
            time.sleep(5 if status["ok"] else 15)
