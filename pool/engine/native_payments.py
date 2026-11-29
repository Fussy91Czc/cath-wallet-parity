"""Local cash settlement from authorized CATH pool rounds using the native command-line wallet."""
from contextlib import closing
from decimal import Decimal
import hashlib
from http.client import HTTPConnection
from io import BytesIO
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from sync_cath import rpc
from verify_candidate import wallet_address
from verify_pool_owner import verify_spend

ATOMS = 100_000_000
HEX64 = re.compile(r"[0-9a-f]{64}")
SCALE = Decimal(ATOMS)


def check(ok, message):
    if not ok:
        raise RuntimeError(message)


def parse_amount(text):
    check(re.fullmatch(r"[0-9]+(?:\.[0-9]{1,8})?",text) is not None,"Invalid native amount")
    value=Decimal(text)*SCALE
    check(value==int(value),"Nonintegral native amount")
    return int(value)


def payment_inputs(raw):
    """Read the RingCT fee and key images committed by the signed bytes."""
    stream = BytesIO(bytes.fromhex(raw))

    def take(size):
        part = stream.read(size)
        check(len(part) == size, "Truncated native payment")
        return part

    def number():
        result = 0
        for offset in range(0, 64, 7):
            byte = take(1)[0]
            result |= (byte & 127) << offset
            if byte < 128:
                check(result < 2**64 and (not offset or byte), "Invalid native integer")
                return result
        raise ValueError("Invalid native integer")

    check(number() == 2 and number() == 0, "Unexpected native payment version or lock")
    inputs = number()
    check(0 < inputs <= 65535, "Invalid payment input count")
    images = []
    for _ in range(inputs):
        check(take(1) == b"\x02", "Unexpected payment input")
        number()
        ring = number()
        check(0 < ring <= 256, "Invalid payment ring size")
        for _ in range(ring):
            number()
        images.append(take(32).hex())
    outputs = number()
    check(0 < outputs <= 65535, "Invalid payment output count")
    for _ in range(outputs):
        number()
        tag = take(1)[0]
        check(tag in (2, 3), "Unexpected payment output")
        take(32 if tag == 2 else 33)
    extra = number()
    check(extra <= len(raw) // 2, "Invalid payment extra length")
    take(extra)
    check(take(1)[0] in (5, 6), "Unexpected RingCT payment type")
    check(len(images) == len(set(images)), "Repeated input in native payout")
    return number(), images


def network_fee(raw):
    return payment_inputs(raw)[0]


class PublicPoolValidator:
    def __init__(self,address):
        self.address = address

    def call(self, method, **params):
        if method=="get_address":
            return {"address":self.address}
        if method=="validate_address":
            try:
                prefix,_,_=wallet_address(params["address"])
                return {"valid":True,"integrated":False,"subaddress":prefix==68}
            except (TypeError,ValueError,OverflowError):
                return {"valid":False}
        if method=="verify":
            try:
                verify_spend(params["address"],params["data"],params["signature"])
                return {"good":True,"signature_type":"spend"}
            except (TypeError,ValueError,OverflowError):
                return {"good":False}
        raise ValueError("Unsupported public validation operation")


class LocalPayoutWallet:
    def __init__(self,binary,digest,directory,node,library_path,address,replica=None):
        self.binary=Path(binary)
        check(self.binary.is_file() and not self.binary.is_symlink(),"Missing native pool wallet executable")
        with self.binary.open("rb") as stream:
            check(hashlib.file_digest(stream,"sha256").hexdigest()==digest,"Unexpected native pool wallet executable")
        self.directory=Path(directory)
        self.node=node
        self.nodes = (node,) if replica is None else (node,replica)
        self.library_path=library_path
        self.address=address
        self.synced=False

    def command(self, command, *, prepare_in=None):
        work=prepare_in or self.directory
        extra=["--do-not-relay"] if prepare_in is not None else []
        opts=[str(self.binary),"--wallet-file",str(self.directory/"cath"),
              "--password-file",str(self.directory/"wallet.pass"),"--daemon-address",f"127.0.0.1:{self.node}",
              "--trusted-daemon","--no-dns","--log-level","0","--log-file","/dev/null",
              "--shared-ringdb-dir",str(self.directory/"rings"),"--max-concurrency","1",
              *extra,"--",*command]
        cli_home=self.directory/"cli-home"
        cli_home.mkdir(exist_ok=True,mode=0o700)
        env=dict(PATH="/usr/bin:/bin",LANG="C.UTF-8",LC_ALL="C.UTF-8",HOME=str(cli_home),
                 LD_LIBRARY_PATH=str(self.library_path))
        q=subprocess.run(opts,env=env,cwd=work,capture_output=True,text=True,timeout=180,stdin=subprocess.DEVNULL)
        check(q.returncode==0 and "Error:" not in q.stdout and "Unknown command:" not in q.stdout,
              "Native wallet did not complete "+command[0])
        return q.stdout

    def refresh(self):
        if not self.synced:
            out=self.command(["refresh"])
            check("refresh failed" not in out.lower() and "refresh done" in out.lower(),"Native payout wallet was not refreshed")
            self.synced=True

    def owns_miner_output(self,txid,height,amount):
        check(HEX64.fullmatch(txid),"Invalid coinbase ID")
        self.refresh()
        data=self.command(["show_transfer",txid])
        h=re.search(r"^Height:\s*(\d+)\b",data,re.M)
        value=re.search(r"^Amount:\s*([0-9.]+)\b",data,re.M)
        return bool(h and value and "Incoming transaction found" in data and f"txid: <{txid}>" in data
                    and int(h[1])==height and parse_amount(value[1])==amount)

    def prepare(self,destinations,fee_recipient,commission_atoms):
        self.synced = False
        self.refresh()
        args=["transfer","normal","16"]
        total=0
        check(0 < commission_atoms <= destinations.get(fee_recipient,0),"Missing pool commission")
        # The native input selector may reorder the remaining destinations after paying the first.
        # Keep the operator at index zero for both fee subtraction and the wallet's output check.
        ordered = [fee_recipient, *(address for address in destinations if address != fee_recipient)]
        for address in ordered:
            amount = destinations[address]
            wallet_address(address)
            check(type(amount) is int and 0<amount<2**64,"Invalid payout value")
            args.extend((address,f"{amount//ATOMS}.{amount%ATOMS:08d}"))
            total+=amount
        check(destinations and 0<total<2**64,"Invalid payout total")
        args.append("subtractfeefrom=0")
        with tempfile.TemporaryDirectory(dir=self.directory,prefix="sign-round-") as temp:
            work=Path(temp)
            output=self.command(args,prepare_in=work)
            records=re.findall(r"Transaction successfully saved to (raw_monero_tx(?:_[0-9]+)?), txid <([0-9a-f]{64})>",output)
            check(records and len({p for p,_ in records})==len(records) and len({h for _,h in records})==len(records),
                  "Local wallet did not prepare a unique transaction set")
            check(len(list(work.glob("raw_monero_tx*")))==len(records),"Unexpected signed transaction files")
            signed=[]
            for name,txid in records:
                raw=(work/name).read_text("ascii").strip()
                check(len(raw)%2==0 and 100<len(raw)<8_000_000 and re.fullmatch(r"[0-9a-f]+",raw),"Invalid native transaction")
                signed.append((txid,raw))
            parsed = [payment_inputs(raw) for _,raw in signed]
            fee = sum(item[0] for item in parsed)
            self.require_unspent([image for _, images in parsed for image in images])
            check(0 < fee < commission_atoms,"Network fee exceeds available pool commission")
            return dict(format="cath-native-raw-v1",signed=signed,network_fee_atoms=fee,
                        commission_gross_atoms=commission_atoms,commission_net_atoms=commission_atoms-fee)

    def post(self,endpoint,payload,port=None):
        with closing(HTTPConnection("127.0.0.1",self.node if port is None else port,timeout=25)) as conn:
            conn.request("POST",endpoint,json.dumps(payload),{"Content-Type":"application/json"})
            with conn.getresponse() as resp:
                check(resp.status==200,"Local node did not accept the request")
                doc=json.loads(resp.read(3500000))
        check(isinstance(doc,dict) and not doc.get("untrusted",False),"Untrusted local node reply")
        return doc

    def spent_states(self, images, port):
        result = self.post("/is_key_image_spent", {"key_images":images},port)
        states = result.get("spent_status")
        check(result.get("status") == "OK" and isinstance(states,list) and len(states)==len(images)
              and all(type(x) is int and x in (0,1,2) for x in states),"Cannot verify native inputs")
        return states

    def require_unspent(self, images):
        check(images and len(set(images))==len(images),"Conflicting native payout inputs")
        for port in self.nodes:
            check(all(x==0 for x in self.spent_states(images,port)),"An input is already spent or reserved")

    def payment_location(self,txid,port):
        check(HEX64.fullmatch(txid),"Invalid payment ID")
        doc=self.post("/get_transactions",{"txs_hashes":[txid],"decode_as_json":False,"prune":True},port)
        check(doc.get("status")=="OK","Cannot verify native payment")
        rows=doc.get("txs",[])
        if not rows:
            check(txid in doc.get("missed_tx",[]),"Ambiguous native payment lookup")
            return ("unknown",None)
        check(len(rows)==1 and rows[0].get("tx_hash")==txid,"Unexpected native payment")
        row=rows[0]
        if row.get("in_pool"):
            return ("pending",None)
        h=row.get("block_height",0)
        check(type(h) is int and h>0,"Missing native payment height")
        block=rpc(port,"get_block",{"height":h})
        check(txid in block.get("tx_hashes",[]),"Payment missing from canonical block")
        header=block["block_header"]
        check(header["height"]==h and HEX64.fullmatch(header["hash"]),"Invalid payout confirmation")
        return ("confirmed",(h,header["hash"]))

    def transaction_state(self,txid):
        locations = [self.payment_location(txid,p) for p in self.nodes]
        if all(row == locations[0] for row in locations):
            return locations[0][0]
        return "pending"

    def relay(self,txid,raw):
        if self.transaction_state(txid)!="unknown":
            return
        self.require_unspent(payment_inputs(raw)[1])
        result=self.post("/send_raw_transaction",{"tx_as_hex":raw,"do_not_relay":False})
        if self.transaction_state(txid)=="unknown":
            check(result.get("status")=="OK" and not result.get("not_relayed"),"Local node declined payment")
            raise RuntimeError("Local node has not yet confirmed receipt of payment")
