#!/usr/bin/env python3
"""Install the CATH operator's release-pinned node, signer and RandomX on Linux."""
import argparse
import fcntl
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "release"))
from fetch import download, digest

BUNDLE = "CATH-Node-1.1.0"
NODE_VERSION = "CATH Native 1.1.0 (mainnet)"
# The signer and RandomX still build from the separately pinned core-source.
SIGNER_VERSION = "CATH Native 1.0.0 (mainnet)"
TOOLS = ROOT / "operator-tools-node-1.1.0"
CONFIG = ROOT / "pool/operator.local.json"


def check_versions(directory):
    profiles = ((directory / BUNDLE / "cath-node", NODE_VERSION),
                (directory / "cath-wallet-cli", SIGNER_VERSION))
    for program, expected in profiles:
        version = subprocess.check_output([str(program), "--version"], text=True, timeout=20)
        if expected not in version:
            raise ValueError(f"Unexpected build profile for {program.name}: expected {expected}")


def build(directory, jobs):
    downloads = ROOT / "downloads"
    downloads.mkdir(exist_ok=True)
    assets = {r["id"]:r for r in json.loads((ROOT / "release/assets.json").read_text())}
    node = download(assets["node"], downloads)
    source = download(assets["core-source"], downloads)
    with tarfile.open(node) as archive:
        archive.extractall(directory, filter="data")
    work = directory / "work"
    with zipfile.ZipFile(source) as archive:
        for row in archive.infolist():
            path = Path(row.filename)
            if path.parts[:1] == ("native",) and ".." not in path.parts:
                archive.extract(row, work)
    run = subprocess.run
    native = work / "native"
    signer = work / "signer"
    rx = work / "randomx"
    run(["cmake", "-S", str(native), "-B", str(signer), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
         "-DCATH_NETWORK=mainnet", "-DMANUAL_SUBMODULES=ON", "-DUSE_DEVICE_TREZOR=OFF",
         "-DBUILD_TESTS=OFF", "-DUSE_LTO=OFF", "-DARCH=x86-64"], check=True)
    run(["cmake", "--build", str(signer), "--target", "simplewallet", "--parallel", str(jobs)], check=True)
    run(["cmake", "-S", str(native / "external/randomx"), "-B", str(rx), "-G", "Ninja",
         "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_SHARED_LIBS=ON"], check=True)
    run(["cmake", "--build", str(rx), "--target", "randomx", "--parallel", str(jobs)], check=True)
    shutil.copy2(signer / "bin/lajkto-wallet-cli", directory / "cath-wallet-cli")
    shutil.copy2(rx / "librandomx.so", directory / "librandomx.so")
    check_versions(directory)
    shutil.rmtree(work)
    manifest = {n:digest(directory / n) for n in ("cath-wallet-cli", "librandomx.so", BUNDLE + "/bin/cathd")}
    (directory / "installed.json").write_text(json.dumps(manifest, indent=2) + "\n")


def install(jobs):
    with (ROOT / ".operator-install.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        if CONFIG.exists():
            print("Existing configuration preserved:", CONFIG)
            return
        if not TOOLS.exists():
            with tempfile.TemporaryDirectory(dir=ROOT, prefix=".operator-build-") as temp:
                stage = Path(temp) / "tools"
                stage.mkdir()
                build(stage, jobs)
                stage.rename(TOOLS)
        checks = json.loads((TOOLS / "installed.json").read_text())
        for name in ("cath-wallet-cli", "librandomx.so", BUNDLE + "/bin/cathd"):
            if digest(TOOLS / name) != checks[name]:
                raise ValueError("Installed file differs from build manifest: " + name)
        check_versions(TOOLS)
        cfg = json.loads((ROOT / "pool/operator.example.json").read_text())
        base = "../" + TOOLS.name + "/"
        cfg.update(wallet_cli=base + "cath-wallet-cli", wallet_cli_sha256=checks["cath-wallet-cli"],
                   node_libraries=base + BUNDLE + "/lib", randomx_library=base + "librandomx.so")
        with tempfile.NamedTemporaryFile(mode="w", dir=CONFIG.parent, delete=False) as f:
            temporary = Path(f.name)
            json.dump(cfg, f, indent=2)
            f.write("\n")
        try:
            os.link(temporary, CONFIG)
        finally:
            temporary.unlink(missing_ok=True)
        print("Installed node bundle:", TOOLS / BUNDLE)
        print("Operator configuration:", CONFIG)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", type=int, default=2)
    args = parser.parse_args()
    if not 1 <= args.jobs <= 64:
        parser.error("--jobs must be between 1 and 64")
    try:
        install(args.jobs)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))
