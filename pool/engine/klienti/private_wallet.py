"""Connect to a local CATH wallet RPC using its private digest-login file."""
from contextlib import contextmanager
import os
from pathlib import Path
import secrets
import subprocess
import time
import json
from hashlib import md5
from http.client import HTTPConnection
from urllib.request import parse_http_list, parse_keqv_list


class WalletRPC:
    def __init__(self, port, auth_file):
        self.port=port
        user,password=auth_file.read_text().strip().split(":",1)
        self.user,self.password=user,password
        self.challenge=None
        self.count=0

    def authorization(self):
        realm,nonce=self.challenge
        self.count+=1
        nc=f"{self.count:08x}";cnonce=secrets.token_hex(16);uri="/json_rpc"
        def digest(value):return md5(value.encode("utf-8"),usedforsecurity=False).hexdigest()
        def quote(value):return '"'+value.replace(chr(92),chr(92)*2).replace('"',chr(92)+'"')+'"'
        ha1=digest(f"{self.user}:{realm}:{self.password}")
        ha2=digest("POST:"+uri)
        response=digest(f"{ha1}:{nonce}:{nc}:{cnonce}:auth:{ha2}")
        fields=dict(username=self.user,realm=realm,nonce=nonce,uri=uri,response=response,cnonce=cnonce)
        return "Digest "+", ".join(f"{k}={quote(v)}" for k,v in fields.items())+f", algorithm=MD5, qop=auth, nc={nc}"

    def call(self, method, **params):
        body=json.dumps(dict(jsonrpc="2.0",id="cath",method=method,params=params)).encode("utf-8")
        conn=HTTPConnection("127.0.0.1",self.port,timeout=45)
        try:
            # The wallet RPC issues nonces per TCP connection.
            self.challenge=None
            for attempt in range(2):
                headers={"Content-Type":"application/json"}
                if self.challenge: headers["Authorization"]=self.authorization()
                conn.request("POST","/json_rpc",body,headers)
                reply=conn.getresponse()
                payload=reply.read()
                if reply.status==200:
                    data=json.loads(payload)
                    break
                if reply.status!=401 or attempt:
                    raise RuntimeError(f"Wallet RPC returned HTTP {reply.status}")
                for value in reply.headers.get_all("WWW-Authenticate",[]):
                    scheme,_,values=value.partition(" ")
                    attrs=parse_keqv_list(parse_http_list(values))
                    if scheme.lower()=="digest" and attrs.get("algorithm","MD5").upper()=="MD5" and "auth" in attrs.get("qop","").split(","):
                        self.challenge=(attrs["realm"],attrs["nonce"]);self.count=0;break
                else: raise RuntimeError("Wallet RPC did not offer a supported Digest login")
        finally:
            conn.close()
        if "error" in data:
            raise RuntimeError(f"{method}: " + str(data["error"].get("message", "RPC error")))
        return data["result"]


@contextmanager
def wallet_session(home, name, node, port, binary_dir=None):
    """Open one development wallet. Keys, password and auto-login file stay in a private directory."""
    area = home / "wallets" / name
    area.mkdir(mode=0o700, parents=True, exist_ok=True)
    pw = area / "wallet.pass"
    if not pw.exists():
        with open(pw, "x", opener=lambda path, flags: os.open(path, flags, 0o600)) as output:
            output.write(secrets.token_urlsafe(40))
    password = pw.read_text()
    args = [str((binary_dir or home/"bin") / "cath-wallet-rpc-regtest"), "--wallet-dir", str(area),
            "--rpc-bind-ip", "127.0.0.1", "--rpc-bind-port", str(port), "--rpc-ssl", "disabled",
            "--daemon-ssl", "disabled", "--daemon-address", f"127.0.0.1:{node}", "--allow-mismatched-daemon-version",
            "--log-file", str(area / "wallet.log"), "--max-log-file-size", "3000000", "--max-log-files", "2"]
    env = dict(os.environ, LD_LIBRARY_PATH=str((binary_dir.parent if binary_dir else home) / "lib"))
    job = subprocess.Popen(args, cwd=area, env=env, stdin=subprocess.DEVNULL,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        ready = time.monotonic() + 30
        while time.monotonic() < ready:
            files = list(area.glob("*.login"))
            if job.poll() is not None:
                raise RuntimeError("Private wallet process exited")
            if len(files) == 1:
                try:
                    api = WalletRPC(port, files[0])
                    api.call("get_version")
                    break
                except (OSError, ValueError, RuntimeError):
                    pass
            time.sleep(.2)
        else:
            raise RuntimeError("Private wallet did not become ready")
        if (area / "cath.keys").exists():
            api.call("open_wallet", filename="cath", password=password)
        else:
            api.call("create_wallet", filename="cath", password=password, language="English")
        yield api
        api.call("store")
    finally:
        if job.poll() is None:
            job.terminate()
            try: job.wait(timeout=12)
            except subprocess.TimeoutExpired:
                job.kill(); job.wait()
