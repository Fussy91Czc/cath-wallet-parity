#!/usr/bin/env python3
"""Install the complete, hash-pinned CATH 1.2.0 operator runtime.

Existing operator settings and private state are never overwritten.
--prepare-upgrade creates a separate configuration for a stopped operator.
"""
import argparse,fcntl,json,os,platform,shutil,subprocess,sys,tarfile,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"release"))
from fetch import download,digest
BUNDLE="CATH-Node-1.2.0"
VERSION="CATH Native 1.2.0 (mainnet)"
TOOLS=ROOT/"operator-tools-node-1.2.0"
CONFIG=ROOT/"pool/operator.local.json"
NEXT=ROOT/"pool/operator.upgrade-1.2.0.json"
ASSET_ID="pool-runtime-1.2.0"

def require(ok,msg):
    if not ok:raise ValueError(msg)

def check_versions(directory):
    env=dict(os.environ,LD_LIBRARY_PATH=str(directory/BUNDLE/"lib"))
    for name in (BUNDLE+"/bin/cathd","cath-wallet-cli","cath-wallet-rpc"):
        out=subprocess.check_output([str(directory/name),"--version"],env=env,text=True,timeout=20)
        require(out.strip()==VERSION,"Unexpected build profile for "+name)
    subprocess.run([directory/"cath-public-pool-ids","--self-test"],env=env,check=True,timeout=10)

def verified_files(directory):
    manifest=json.loads((directory/"installed.json").read_text())
    require(isinstance(manifest,dict) and len(manifest)<256,"Invalid runtime inventory")
    for p in directory.rglob("*"):
        require(not p.is_symlink(),"Unexpected runtime symlink")
    actual={str(p.relative_to(directory)) for p in directory.rglob("*") if p.is_file() and p.name!="installed.json"}
    require(actual==set(manifest),"Runtime inventory differs")
    for name,expected in manifest.items():
        p=directory/name
        require(p.is_relative_to(directory) and digest(p)==expected,"Runtime file differs: "+name)
    for name in ("cath-wallet-cli","cath-wallet-rpc","librandomx.so","cath-public-pool-ids",BUNDLE+"/bin/cathd"):
        require(name in manifest,"Missing runtime tool")
    return manifest

def install_runtime():
    require(platform.system()=="Linux" and platform.machine().lower() in ("x86_64","amd64"),
            "This operator runtime requires Linux x86_64")
    assets={a["id"]:a for a in json.loads((ROOT/"release/assets.json").read_text())}
    asset=assets[ASSET_ID]
    local=ROOT/"release-assets"/asset["name"]
    if local.is_file():
        archive=local
        require(not archive.is_symlink() and archive.stat().st_size==asset["bytes"] and digest(archive)==asset["sha256"],
                "Bundled runtime archive differs from reviewed release")
    else:
        downloads=ROOT/"downloads";downloads.mkdir(exist_ok=True)
        archive=download(asset,downloads)
    with tempfile.TemporaryDirectory(dir=ROOT,prefix=".operator-runtime-") as temp:
        stage=Path(temp)
        with tarfile.open(archive,"r:gz") as t:
            rows=t.getmembers()
            require(len(rows)<=512 and sum(m.size for m in rows)<=256*1024*1024,"Oversize runtime")
            names=set()
            for m in rows:
                path=Path(m.name)
                require(not path.is_absolute() and ".." not in path.parts and path.parts[:1]==(TOOLS.name,) and
                        (m.isfile() or m.isdir()) and m.name not in names,"Unexpected runtime archive entry")
                names.add(m.name)
            t.extractall(stage,filter="data")
        new=stage/TOOLS.name
        manifest=verified_files(new)
        check_versions(new)
        if TOOLS.exists():
            require(not TOOLS.is_symlink() and verified_files(TOOLS)==manifest,
                    "Existing runtime differs from signed release; do not overwrite")
        else:new.rename(TOOLS)
    check_versions(TOOLS)
    return manifest

def write_new(path,cfg):
    with tempfile.NamedTemporaryFile(mode="w",dir=path.parent,delete=False) as f:
        tmp=Path(f.name);os.fchmod(f.fileno(),0o600)
        json.dump(cfg,f,indent=2);f.write("\n");f.flush();os.fsync(f.fileno())
    try:os.link(tmp,path)
    finally:tmp.unlink(missing_ok=True)

def install(upgrade=False,data_a=None,data_b=None):
    os.umask(0o077)
    with (ROOT/".operator-install.lock").open("a") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX)
        manifest=install_runtime()
        if CONFIG.exists():
            require(CONFIG.is_file() and not CONFIG.is_symlink(),"Invalid existing configuration")
            if not upgrade:
                print("Existing configuration preserved:",CONFIG)
                print("Run --prepare-upgrade with the original replica directories to stage updated paths.")
                return
            require(data_a is not None and data_b is not None,"Specify both ORIGINAL replica data directories")
            require(not NEXT.exists(),"Upgrade configuration already staged")
            cfg=json.loads(CONFIG.read_text());dest=NEXT
            cfg["node_data_dirs"]=[str(data_a.expanduser().resolve()),str(data_b.expanduser().resolve())]
            for p in map(Path,cfg["node_data_dirs"]):
                require(p.is_dir() and (p/"lmdb/data.mdb").is_file() and not p.is_symlink(),"Existing replica ledger is missing")
        else:
            require(not upgrade,"No previous configuration to upgrade")
            cfg=json.loads((ROOT/"pool/operator.example.json").read_text());dest=CONFIG
            if data_a is not None and data_b is not None:
                cfg["node_data_dirs"]=[str(data_a.expanduser().resolve()),str(data_b.expanduser().resolve())]
        require(len(cfg["node_data_dirs"])==2 and len({str(Path(x).expanduser().resolve()) for x in cfg["node_data_dirs"]})==2,"Choose two distinct replicas")
        prefix="../"+TOOLS.name+"/"
        cfg.update(wallet_cli=prefix+"cath-wallet-cli",wallet_cli_sha256=manifest["cath-wallet-cli"],
                   node_libraries=prefix+BUNDLE+"/lib",randomx_library=prefix+"librandomx.so")
        write_new(dest,cfg)
        print("Installed full CATH 1.2.0 runtime:",TOOLS)
        print("Operator configuration:",dest)
        if upgrade:print("Old configuration and all data unchanged. Stop old services and use the staged configuration.")

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--prepare-upgrade",action="store_true")
    p.add_argument("--data-a",type=Path);p.add_argument("--data-b",type=Path)
    p.add_argument("--jobs",type=int,default=2,help=argparse.SUPPRESS)
    a=p.parse_args()
    if (a.data_a is None)!=(a.data_b is None):p.error("Provide both replica directories")
    try:install(a.prepare_upgrade,a.data_a,a.data_b)
    except (OSError,ValueError,RuntimeError,subprocess.SubprocessError) as e:sys.exit(str(e))
