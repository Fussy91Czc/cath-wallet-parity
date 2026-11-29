"""Create a local, encrypted CATH payout wallet and sign its public policy."""
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import resource
import secrets
import socket
import stat
import subprocess
import sys
import tempfile
from datetime import datetime, timezone
from verify_pool_owner import GENESIS, RECIPIENT, message, verify

def check(value,message):
    if not value:
        raise RuntimeError(message)


def write_once(path,contents):
    data=contents.encode("utf-8")
    if path.exists():
        check(not path.is_symlink() and path.is_file() and path.read_bytes()==data,
              "Conflicting configuration: "+path.name)
        return
    with tempfile.NamedTemporaryFile(dir=path.parent,delete=False) as f:
        name=f.name
        os.fchmod(f.fileno(),0o600)
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    try:
        os.link(name,path)
    finally:
        os.unlink(name)


def native(config,home,options,command,creation=False):
    cmd=[str(config.cli),"--daemon-address",f"127.0.0.1:{config.nodes[0]}","--trusted-daemon",
         "--offline","--no-dns","--log-level","0","--log-file","/dev/null",
         "--shared-ringdb-dir",str(home/"rings"),"--password-file",str(home/"wallet.pass"),
         *options,"--",*command]
    private_home=home/"cli-home"
    private_home.mkdir(mode=0o700,exist_ok=True)
    env=dict(PATH="/usr/bin:/bin",LANG="C.UTF-8",LC_ALL="C.UTF-8",HOME=str(private_home),
             LD_LIBRARY_PATH=str(config.lib))
    if command[:2] == ["set","refresh-from-block-height"]:
        # Changing persistent wallet preferences requires one fresh local password read.
        with (home/"wallet.pass").open("rb") as confirmation:
            q=subprocess.run(cmd,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,
                             stdin=confirmation,cwd=home,env=env,timeout=80)
        check(q.returncode==0,"Could not set scan height")
        return ""
    q=subprocess.run(cmd,stdout=subprocess.DEVNULL if creation else subprocess.PIPE,stderr=subprocess.DEVNULL,
                     stdin=subprocess.DEVNULL,cwd=home,env=env,timeout=80)
    check(q.returncode==0,"Native wallet operation failed: "+("new" if creation else command[0]))
    if creation:return ""
    out=q.stdout.decode(errors="replace")
    check("Failed to open" not in out and "Error:" not in out,"Native wallet rejected "+command[0])
    return out


def identity(config,home):
    if not (home/"cath.keys").exists():
        check(not any((home/f).exists() for f in ("cath","cath.address.txt")),"Incomplete prior wallet; preserve original")
        if not (home/"wallet.pass").is_file():
            write_once(home/"wallet.pass",secrets.token_urlsafe(48)+"\n")
        native(config,home,["--generate-new-wallet",str(home/"cath"),"--create-address-file","--mnemonic-language","English"],
               ["address"],creation=True)
    wanted=home/"cath.address.txt"
    check(wanted.is_file(),"Missing native address file")
    address=wanted.read_text().strip()
    from verify_candidate import address_keys
    address_keys(address)
    check(address!=RECIPIENT,"Wallet must have a separate identity")
    opt=["--wallet-file",str(home/"cath")]
    check(address in native(config,home,opt,["address"]),"Public address differs on wallet reopen")
    # A newly created offline wallet must scan from genesis when the local node is connected.
    native(config,home,opt,["set","refresh-from-block-height","0"])
    settings=native(config,home,opt,["set"])
    check(re.search(r"refresh-from-block-height\s*=\s*0\b",settings),"Unexpected initial scan height")
    msg=message(address)
    challenge=home/"owner-message.txt"
    write_once(challenge,msg)
    fp=home/"owner-proof.json"
    if fp.exists():
        proof=json.loads(fp.read_text())
    else:
        out=native(config,home,opt,["sign",str(challenge)])
        signatures=re.findall(r"SigV2[1-9A-HJ-NP-Za-km-z]{88}",out)
        check(len(signatures)==1,"No unique native ownership signature")
        proof=dict(format="CATH-POOL-PAYOUT-OWNER-1",network="cath-htp-mainnet",genesis=GENESIS,address=address,
                   purpose="payout-only",commission_recipient=RECIPIENT,shared_bps=100,solo_bps=200,
                   message=msg,signature=signatures[0],created_utc=datetime.now(timezone.utc).isoformat(),
                   host=socket.gethostname())
    check(verify(proof)==address,"Independent proof verification failed")
    check("Good signature from " + address in native(config,home,opt,["verify",str(challenge),address,proof["signature"]]),
          "Native verifier did not accept proof")
    write_once(fp,json.dumps(proof,sort_keys=True,indent=2)+"\n")
    for fname in ("cath.keys","cath","wallet.pass"):
        st=(home/fname).lstat()
        check(stat.S_ISREG(st.st_mode) and st.st_uid==os.geteuid() and st.st_mode&0o077==0,"Nonprivate wallet files")
    return proof
