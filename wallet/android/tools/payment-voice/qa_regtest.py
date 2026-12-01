from pathlib import Path
from urllib.request import Request, urlopen
import hashlib
import json
import os
import secrets
import socket
import subprocess
import tempfile
import time

def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1",0))
        return sock.getsockname()[1]

def rpc_method(port, method, params=None):
    req=Request(f"http://127.0.0.1:{port}/json_rpc",
                json.dumps(dict(jsonrpc="2.0",id="qa",method=method,params=params or {})).encode(),
                {"Content-Type":"application/json"})
    with urlopen(req,timeout=140) as response:
        body=json.load(response)
    assert "result" in body, (method, body)
    return body["result"]

def wait_for(port,method,proc,log):
    for _ in range(60):
        if proc.poll() is not None:
            log.seek(0)
            raise RuntimeError(log.read()[:1700])
        try:
            return rpc_method(port,method)
        except OSError:
            time.sleep(.3)
    raise RuntimeError(f"Local {method} timed out")

def verify(work):
    tools_root=Path("L:/Dev/CATH/Native/CATH-Native-1.0.0/win64/bin")
    env={**os.environ, "PATH": r"L:\Dev\msys64\mingw64\bin;" + os.environ["PATH"]}
    daemon_port,wallet_port,p2p_port=free_port(),free_port(),free_port()
    (work/"wallets").mkdir()
    with (work/"daemon.stdout").open("w+",encoding="utf-8",errors="replace") as dlog, \
         (work/"wallet.stdout").open("w+",encoding="utf-8",errors="replace") as wlog:
        processes=[]
        def start(exe,args,log):
            p=subprocess.Popen([str((tools_root if not exe.startswith("cathd") else tools_root.parents[1].parent/"CATH-Native-0.8.3-dev/win64/bin")/exe),*args],env=env,cwd=work,
                stdin=subprocess.PIPE,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
            processes.append(p)
            return p
        try:
            d=start("cathd-regtest.exe",["--regtest","--offline","--data-dir",str(work/"chain"),"--p2p-bind-ip","127.0.0.1",
                    "--p2p-bind-port",str(p2p_port),"--rpc-bind-ip","127.0.0.1","--rpc-bind-port",str(daemon_port),
                    "--rpc-ssl","disabled","--no-zmq","--fixed-difficulty","1"],dlog)
            wait_for(daemon_port,"get_info",d,dlog)
            print("Isolated regtest node responding",flush=True)
            w=start("cath-wallet-rpc-regtest.exe",["--wallet-dir",str(work/"wallets"),
                    "--daemon-address",f"127.0.0.1:{daemon_port}","--rpc-bind-ip","127.0.0.1",
                    "--rpc-bind-port",str(wallet_port),"--rpc-ssl","disabled","--daemon-ssl","disabled",
                    "--disable-rpc-login","--allow-mismatched-daemon-version"],wlog)
            wait_for(wallet_port,"get_version",w,wlog)
            wallet=lambda *a: rpc_method(wallet_port,*a)
            node=lambda *a: rpc_method(daemon_port,*a)
            addresses={}
            passwords={}
            for label in ["alice","bob"]:
                pw=secrets.token_hex(20)
                wallet("create_wallet",{"filename":label,"password":pw,"language":"English"})
                addresses[label]=wallet("get_address",{"account_index":0})["address"]
                passwords[label]=pw
                wallet("close_wallet")
            alice,bob=addresses["alice"],addresses["bob"]
            assert len(alice)==95 and len(bob)==95
            count=0
            for _ in range(16):
                generated=node("generateblocks",{"wallet_address":alice,"amount_of_blocks":4})
                count=generated["height"]
                if count >= 84: break
            print(f"Mined blocks locally: {count}",flush=True)
            wallet("open_wallet",{"filename":"alice","password":passwords["alice"]})
            wallet("refresh")
            assert wallet("get_balance",{"account_index":0})["unlocked_balance"] > 1000000
            pid="56530a0001234567"
            invoice=wallet("make_integrated_address",{"standard_address":bob,"payment_id":pid})
            tx=wallet("transfer",{"destinations":[{"address":invoice["integrated_address"],"amount":1000000}],
                                   "account_index":0,"do_not_relay":True,"get_tx_metadata":True})
            txid=tx["tx_hash"]
            relayed=wallet("relay_tx",{"hex":tx["tx_metadata"]})
            assert relayed["tx_hash"]==txid,relayed
            digest=hashlib.sha256(b"sealed synthetic clip").hexdigest()
            msg=f"CATH-VOICE-PROOF-1\n{bob}\n{txid}\n{digest}\nogg"
            proof=wallet("get_tx_proof",{"txid":txid,"address":bob,"message":msg})["signature"]
            assert proof.startswith("OutProofV2")
            node("generateblocks",{"wallet_address":alice,"amount_of_blocks":1})
            wallet("close_wallet")
            wallet("open_wallet",{"filename":"bob","password":passwords["bob"]})
            wallet("refresh")
            check=wallet("check_tx_proof",{"txid":txid,"address":bob,"message":msg,"signature":proof})
            assert check["good"] and check["received"]==1000000,check
            tamper=wallet("check_tx_proof",{"txid":txid,"address":bob,"message":msg+"!","signature":proof})
            assert not tamper["good"],tamper
            history=wallet("get_transfers",{"in":True,"account_index":0})
            assert any(row["txid"]==txid and row["payment_id"]==pid for row in history["in"]),history
            print("Isolated CATH relay, native playback proof, tamper rejection and exact VS in incoming history passed.")
        finally:
            for proc in reversed(processes):
                if proc.poll() is None:
                    proc.terminate()
                proc.wait(15)
if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="cath-108-regtest-") as root:
        verify(Path(root))
