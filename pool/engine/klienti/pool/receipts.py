"""Durable outbox for bound RandomX jobs. Amounts shown as spendable come from wallets."""
from dataclasses import dataclass
import json
from pool import Job
from native_pool import Commitment
from htp import Candidate
from sync_cath import rpc, RpcError

def receipt_matches_address(raw, address):
    """Compare the CMR2 payee with the keys in a wallet-RPC validated primary address."""
    alphabet="123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"
    sizes={2:1,3:2,5:3,6:4,7:5,9:6,10:7,11:8}
    decoded=bytearray()
    try:
        for start in range(0,len(address),11):
            group=address[start:start+11]
            value=0
            for letter in group:
                value=value*58+alphabet.index(letter)
            decoded.extend(value.to_bytes(sizes[len(group)],'big'))
        return len(decoded)>=69 and decoded[-68:-4]==bytes.fromhex(raw)[48:112]
    except (ValueError,KeyError,OverflowError):
        return False

def coinbase_receipts(tx):
    """Parse native transaction-extra fields to identify on-chain receipt bytes."""
    data=tx['extra']
    data=bytes.fromhex(data) if isinstance(data,str) else bytes(data)
    receipts=[]
    pos=0
    while pos<len(data):
        tag=data[pos]
        pos+=1
        if tag==0: continue
        if tag==1:
            pos+=32
        elif tag in (2,4):
            size=0
            for shift in range(0,64,7):
                if pos>=len(data):return []
                part=data[pos];pos+=1
                size|=(part&127)<<shift
                if part<128:break
            else:return []
            if tag==4:size*=32
            if pos+size>len(data):return []
            if tag==2 and size==164 and data[pos:pos+4]==b'CMR2':
                receipts.append(data[pos:pos+size].hex())
            pos+=size
        else:return []
    return receipts if pos==len(data) else []


@dataclass(frozen=True)
class ManaJob(Job):
    share_limit: int
    prefix: str
    member_blob: str

class Receipts:
    def __init__(self, db):
        self.db=db
        db.executescript("""
          CREATE TABLE IF NOT EXISTS mana_receipts(
            raw TEXT PRIMARY KEY, address TEXT NOT NULL, anchor TEXT NOT NULL, first_height INTEGER NOT NULL,
            units TEXT NOT NULL, state TEXT NOT NULL, native_id TEXT, confirmed_height INTEGER, last_check INTEGER);
          CREATE INDEX IF NOT EXISTS mana_receipts_owner ON mana_receipts(address,state);
          CREATE TABLE IF NOT EXISTS mana_winning_member(anchor TEXT PRIMARY KEY, blob TEXT NOT NULL);
        """)

        columns={col[1] for col in db.execute('PRAGMA table_info(mana_receipts)')}
        if 'confirmed_hash' not in columns:
            db.execute('ALTER TABLE mana_receipts ADD COLUMN confirmed_hash TEXT')

    def enqueue(self,job,nonce,address,height):
        raw=job.prefix+nonce.to_bytes(4,'little').hex()
        units=(1<<256)//(job.share_limit+1)
        self.db.execute("""INSERT OR IGNORE INTO mana_receipts(raw,address,anchor,first_height,units,state)
                           VALUES(?,?,?,?,?,'queued')""",(raw,address,job.template.parent,height,str(units)))
        return raw

    def update(self,port,raw,action='check'):
        result=rpc(port,'cath_mana',dict(action=action,receipt=raw))
        if result['state']=='duplicate':
            result=rpc(port,'cath_mana',dict(action='check',receipt=raw))
        self.db.execute('UPDATE mana_receipts SET native_id=?,state=? WHERE raw=?',
                        (result['digest'],result['state'],raw))
        return result['state']

    def relay(self,port,raw,address,permitted):
        checked=rpc(port,'cath_mana',dict(action='submit',receipt=raw),timeout=15)
        status=checked['state']
        if permitted:
            effective=rpc(port,'cath_mana',dict(action='check',receipt=raw))['state'] if status=='duplicate' else status
            if effective=='pending':
                packed=bytes.fromhex(raw)
                anchor=packed[4:36].hex()
                header=rpc(port,'get_block_header_by_hash',dict(hash=anchor))['block_header']
                self.db.execute("""INSERT OR IGNORE INTO mana_receipts
                    (raw,address,anchor,first_height,units,state,native_id) VALUES(?,?,?,?,?,?,?)""",
                    (raw,address,anchor,header['height']+1,str(int.from_bytes(packed[112:120],'little')),effective,checked['digest']))
        return dict(state=status,id=checked['digest'])

    def eligible(self,port,height):
        # Native validation is repeated on the active branch. Previously confirmed
        # proofs can become pending again within the consensus redemption window.
        self.confirmations(port,height)
        self.db.execute("UPDATE mana_receipts SET state='expired' WHERE first_height<? AND confirmed_hash IS NULL AND state IN ('queued','pending')",(height-72,))
        candidates=self.db.execute("""SELECT raw FROM mana_receipts WHERE first_height >= ?
          AND first_height<=? AND confirmed_hash IS NULL ORDER BY raw""",(max(0,height-72),height)).fetchall()
        eligible=[]
        for (raw,) in candidates:
            try:
                state=self.update(port,raw)
            except RpcError:
                self.db.execute("UPDATE mana_receipts SET state='off_branch' WHERE raw=?",(raw,))
                continue
            if state=='pending':
                eligible.append(raw)
                if len(eligible)==16: break
        return eligible

    def record_confirmation(self,height,block_hash,miner_tx):
        if not miner_tx or not miner_tx.get('vin') or 'gen' not in miner_tx['vin'][0]:
            return
        for raw in coinbase_receipts(miner_tx):
            self.db.execute("UPDATE mana_receipts SET state='confirmed',confirmed_height=?,confirmed_hash=? WHERE raw=?",
                            (height,block_hash,raw))

    def confirmations(self,port,tip_height):
        # A long reorg may move already mature claims, including ones outside the submission window.
        for height,block_hash in self.db.execute("SELECT DISTINCT confirmed_height,confirmed_hash FROM mana_receipts WHERE confirmed_hash IS NOT NULL").fetchall():
            if height<tip_height:
                header=rpc(port,'get_block_header_by_height',dict(height=height))['block_header']
                if header['hash']==block_hash: continue
            self.db.execute("UPDATE mana_receipts SET state='off_branch',confirmed_height=NULL,confirmed_hash=NULL WHERE confirmed_hash=?",(block_hash,))
        active=self.db.execute("SELECT min(first_height) FROM mana_receipts WHERE confirmed_hash IS NULL AND first_height>=?",(max(0,tip_height-72),)).fetchone()[0]
        if active is None:return
        for height in range(active,tip_height):
            row=rpc(port,'get_block',dict(height=height))
            self.record_confirmation(height,row['block_header']['hash'],json.loads(row['json'])['miner_tx'])

    def counts(self,address):
        return dict(self.db.execute('SELECT state,count(*) FROM mana_receipts WHERE address=? GROUP BY state',(address,)))

def bind_job(pool,session,base,member=None):
    address=session.worker.split('.',1)[0]
    if pool.wallet.call("validate_address",address=address,any_net_type=False,allow_openalias=False).get("subaddress"):
        return base
    requested=pool.mana_units or max(1,(1<<256)//min(1<<256,4*(base.target+1)))
    member=pool.plan.members['randomx'] if member is None else member
    answer=rpc(pool.daemon_port,'cath_mana',dict(action='bind',block_blob=member.template_blob,
                   address=address,units=requested,salt=pool.mana_salt()))
    if answer['state']!='bound' or len(answer['prefix'])!=320 or len(answer['digest'])!=64:
        raise ValueError('Incomplete native CATH job binding')
    template=Candidate('randomx',pool.plan.anchor,base.template.timestamp,0,payment=Commitment(answer['digest']))
    return ManaJob(base.id,template,base.target,(1<<256)//requested-1,answer['prefix'],answer['block_blob'])
