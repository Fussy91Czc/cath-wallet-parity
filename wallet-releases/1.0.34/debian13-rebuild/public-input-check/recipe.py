#!/usr/bin/env python3
"""Build the pinned public CATH native source twice in fresh Debian 13 directories.

This recipe does not execute either old or newly built wallet RPC, change AV
settings, install packages, contact a node, or alter the retained source tree.
It uses the installed Debian toolchain and records its package/file identities.
"""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import subprocess
import tempfile
import zipfile

COMMIT = "8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03"
PUBLIC_ZIP_SHA = "d74fa92f937cce4743b476356c5c7527027616b83f18b3e8dd5d1c681fe3680b"
SOURCE_TREE = "132f2f49a5b7c2256827cba7ca98519b46fa48c9"
SOURCE_EPOCH = "1796582407"
VERSION_SOURCE_SHA = "045c0945f1ee527a4d7977725bfb875bc90365ae4a0fb071e02c75d7bb94f4e8"
VERSION_SOURCE = '''#define DEF_MONERO_VERSION_TAG "8a1c278a2"
#define DEF_MONERO_VERSION "0.18.5.1"
#define DEF_MONERO_RELEASE_NAME "Lajkto Genesis"
#define DEF_MONERO_VERSION_FULL DEF_MONERO_VERSION "-" DEF_MONERO_VERSION_TAG
#define DEF_MONERO_VERSION_IS_RELEASE false

#include "version.h"

const char* const MONERO_VERSION_TAG = DEF_MONERO_VERSION_TAG;
const char* const MONERO_VERSION = DEF_MONERO_VERSION;
const char* const MONERO_RELEASE_NAME = DEF_MONERO_RELEASE_NAME;
const char* const MONERO_VERSION_FULL = DEF_MONERO_VERSION_FULL;
const bool MONERO_VERSION_IS_RELEASE = DEF_MONERO_VERSION_IS_RELEASE;
'''
PROFILE = {
    "CATH_NETWORK": "mainnet", "CATH_STAKING_HEIGHT": "10000",
    "CATH_PQ_PREACTIVATION": "ON", "CATH_PQ_MAINNET_RELEASE": "ON",
    "CATH_PQ_RELEASE_HEIGHT": "4657", "CATH_FOUNDER_CANDIDATE": "OFF",
    "CATH_STAKING_DEVNET": "OFF", "CATH_PQ_LAB": "OFF",
    "CATH_PQ_LEDGER_LAB": "OFF", "CATH_PQ_MIGRATION_LAB": "OFF",
    "CATH_PQ_CHANGE_LAB": "OFF", "CATH_PQ_STAKE_LAB": "OFF",
    "CATH_PQ_EARLY_REHEARSAL": "OFF", "CATH_PQ_SCHEDULED_MAINNET": "OFF",
}
BUILD_OPTIONS = {
    "CMAKE_BUILD_TYPE": "Release", "BUILD_TAG": "linux-x64", "ARCH": "x86-64",
    "MANUAL_SUBMODULES": "ON", "STATIC": "OFF", "BUILD_TESTS": "OFF",
    "USE_DEVICE_TREZOR": "OFF", "USE_CCACHE": "OFF", "CMAKE_SKIP_RPATH": "ON",
    "BUILD_DOCUMENTATION": "OFF", "BUILD_GUI_DEPS": "OFF", "BUILD_LAJKTO_GUI": "OFF",
}


def now():
    return datetime.now(timezone.utc).isoformat()


def need(condition, message):
    if not condition:
        raise RuntimeError(message)


def file_pin(path):
    h, size = hashlib.sha256(), 0
    with Path(path).open("rb") as handle:
        while chunk := handle.read(1024 * 1024):
            h.update(chunk)
            size += len(chunk)
    return {"bytes": size, "sha256": h.hexdigest()}


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2, sort_keys=True) + "\n")


def output(argv, *, cwd=None, env=None):
    result = subprocess.run(argv, cwd=cwd, env=env, capture_output=True, text=True, check=True)
    return result.stdout.strip()


def source_inventory(source, filenames=None):
    files = filenames if filenames is not None else subprocess.check_output(["git", "ls-files", "-z"], cwd=source).split(b"\0")
    inventory = {}
    for raw in files:
        if not raw:
            continue
        name = os.fsdecode(raw)
        path = source / name
        mode = path.lstat().st_mode
        need(stat.S_ISREG(mode), "Unexpected non-regular tracked source: " + name)
        inventory[name] = {"mode": stat.S_IMODE(mode), **file_pin(path)}
    return inventory


def public_archive(archive, destination=None):
    """Verify the fixed public ZIP; optionally unpack into a new empty directory."""
    need(file_pin(archive) == {"bytes": 10890196, "sha256": PUBLIC_ZIP_SHA}, "Public ZIP identity differs")
    inventory = {}
    with zipfile.ZipFile(archive) as handle:
        infos = [info for info in handle.infolist() if not info.is_dir()]
        need(len(infos) == 2257 and sum(info.file_size for info in infos) < 200 * 1024 * 1024, "Public ZIP inventory differs")
        if destination is not None:
            destination.mkdir(mode=0o700)
        for info in infos:
            name, path = info.filename, PurePosixPath(info.filename)
            mode = info.external_attr >> 16
            need(not path.is_absolute() and ".." not in path.parts and ".git" not in path.parts
                 and "\\" not in name and name not in inventory and not stat.S_ISLNK(mode), "Unsafe archive member")
            data = handle.read(info)
            permissions = stat.S_IMODE(mode) or 0o644
            inventory[name] = {"mode": permissions, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}
            if destination is not None:
                target = destination.joinpath(*path.parts)
                target.parent.mkdir(parents=True, exist_ok=True)
                with target.open("xb") as stream:
                    stream.write(data)
                target.chmod(permissions)
    return inventory


def parse_cache(path):
    parsed = {}
    for line in path.read_text().splitlines():
        if not line or line.startswith(("#", "//")) or "=" not in line or ":" not in line.split("=", 1)[0]:
            continue
        key, value = line.split("=", 1)
        parsed[key.split(":", 1)[0]] = value
    return parsed


def toolchain_snapshot():
    versions = {}
    for name in ("gcc", "g++", "ld", "as", "ar", "cmake", "ninja", "git", "python3", "pkg-config", "lrelease"):
        found = shutil.which(name, path="/usr/bin:/bin")
        if found is None:
            versions[name] = {"available": False}
            continue
        real = Path(found).resolve()
        query = subprocess.run([found, "-version" if name == "lrelease" else "--version"], capture_output=True, text=True)
        versions[name] = {"path": found, "resolved": str(real), **file_pin(real),
                          "version_exit": query.returncode, "version": (query.stdout + query.stderr).splitlines()[:2]}
    packages = output(["dpkg-query", "-W", "-f=${binary:Package}\t${Version}\t${db:Status-Status}\n"])
    selected = {}
    prefixes = ("gcc", "g++", "cpp", "binutils", "cmake", "ninja", "make", "git", "python3", "pkgconf",
                "libgcc", "libstdc++", "libc6", "libboost", "libssl", "openssl", "libsodium", "libunbound",
                "libzmq", "libhidapi", "libreadline", "libpgm", "libnorm", "libkrb5", "libgssapi", "libbsd",
                "libmd", "libprotokit", "libicu", "liblzma", "libexpat", "zlib1g", "libusb", "libevent",
                "libqt5core", "libqt5xml", "qttools5", "qtchooser")
    for line in packages.splitlines():
        name, version, status = line.split("\t")
        if status == "installed" and name.startswith(prefixes):
            selected[name] = version
    return {"os_release": Path("/etc/os-release").read_text(), "tools": versions, "packages": selected}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source_group = parser.add_mutually_exclusive_group(required=True)
    source_group.add_argument("--retained-source", type=Path)
    source_group.add_argument("--public-source-zip", type=Path,
                              help="Exact public CATH-Native-1.2.0-source.zip; no private checkout required")
    parser.add_argument("--parent", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    source = args.retained_source.resolve(strict=True) if args.retained_source else None
    archive = args.public_source_zip.resolve(strict=True) if args.public_source_zip else None
    if source is not None:
        need(output(["git", "rev-parse", "HEAD"], cwd=source) == COMMIT, "Retained source commit differs")
        need(not output(["git", "status", "--porcelain"], cwd=source), "Retained source is not clean")
        need(not output(["git", "submodule", "status"], cwd=source), "Expected vendored dependencies, found submodules")
    need(1 <= args.jobs <= 8, "Use one to eight build workers")
    need('VERSION_ID="13"' in Path("/etc/os-release").read_text(), "Recipe requires Debian 13")
    stage = Path(tempfile.mkdtemp(prefix="cath-debian13-rebuild-", dir=args.parent.resolve(strict=True)))
    stage.chmod(0o700)
    evidence = stage / "evidence"
    evidence.mkdir()
    receipt = {"schema": "cath-debian13-native-rebuild-v1", "status": "running", "started_utc": now(),
               "source_commit": COMMIT, "public_source_zip_sha256": PUBLIC_ZIP_SHA,
               "profile": PROFILE, "build_options": BUILD_OPTIONS, "runs": [],
               "old_rpc_executed": False, "new_rpc_executed": False, "wallet_data_accessed": False,
               "security_controls_changed": False, "system_packages_changed": False,
               "build_network_required": False, "network_namespace_isolation": False,
               "source_input": "retained_git" if source is not None else "verified_public_zip",
               "scope": "Two fresh source/build directories on the same recorded Debian 13 host; not two independently provisioned hosts"}
    print(json.dumps({"stage": str(stage), "receipt": str(evidence / "rebuild.json")}), flush=True)
    try:
        inventory = source_inventory(source) if source is not None else public_archive(archive)
        need(len(inventory) == (2665 if source is not None else 2257), "Source inventory count differs")
        write_json(evidence / "source-files.json", inventory)
        receipt["source_inventory"] = {"name": "source-files.json", **file_pin(evidence / "source-files.json")}
        epoch = output(["git", "show", "-s", "--format=%ct", COMMIT], cwd=source) if source is not None else SOURCE_EPOCH
        need(epoch == SOURCE_EPOCH, "Invalid source epoch")
        receipt["source_date_epoch"] = int(epoch)
        receipt["source_tree"] = SOURCE_TREE
        if source is not None:
            need(output(["git", "rev-parse", "HEAD^{tree}"], cwd=source) == SOURCE_TREE, "Source tree differs")
        toolchain = toolchain_snapshot()
        write_json(evidence / "toolchain-before.json", toolchain)
        receipt["toolchain_before"] = {"name": "toolchain-before.json", **file_pin(evidence / "toolchain-before.json")}
        verify = subprocess.run(["dpkg", "--verify", *toolchain["packages"]], capture_output=True, text=True)
        (evidence / "dpkg-verify.log").write_text(verify.stdout + verify.stderr)
        receipt["dpkg_local_metadata_verification"] = {"exit_code": verify.returncode, **file_pin(evidence / "dpkg-verify.log")}
        need(verify.returncode == 0 and not verify.stdout and not verify.stderr, "Installed toolchain/dependency files differ from local dpkg metadata")

        for label in ("a", "b"):
            run = {"label": label, "started_utc": now(), "stages": []}
            receipt["runs"].append(run)
            src, build, temp = stage / ("source-" + label), stage / ("build-" + label), stage / ("tmp-" + label)
            temp.mkdir(mode=0o700)
            home = stage / ("home-" + label)
            home.mkdir(mode=0o700)
            env = {"PATH": "/usr/bin:/bin", "HOME": str(home), "TMPDIR": str(temp), "LC_ALL": "C", "LANG": "C",
                   "TZ": "UTC", "SOURCE_DATE_EPOCH": epoch, "CCACHE_DISABLE": "1", "GIT_CONFIG_NOSYSTEM": "1",
                   "GIT_CONFIG_GLOBAL": "/dev/null", "GIT_TERMINAL_PROMPT": "0", "CMAKE_BUILD_PARALLEL_LEVEL": str(args.jobs)}
            env["GIT_CEILING_DIRECTORIES"] = str(stage)

            def execute(name, argv):
                log = evidence / (label + "-" + name + ".log")
                row = {"name": name, "argv": argv, "started_utc": now(), "log": log.name}
                run["stages"].append(row)
                print(json.dumps({"run": label, "stage": name, "time": now()}), flush=True)
                with log.open("wb") as handle:
                    result = subprocess.run(argv, env=env, cwd=stage, stdout=handle, stderr=subprocess.STDOUT)
                row.update(exit_code=result.returncode, finished_utc=now(), **file_pin(log))
                write_json(evidence / "rebuild.json", receipt)
                need(result.returncode == 0, "Failed " + label + " " + name + "; inspect " + log.name)

            if source is not None:
                execute("clone", ["git", "clone", "--no-hardlinks", "--no-checkout", str(source), str(src)])
                execute("checkout", ["git", "-C", str(src), "checkout", "--detach", COMMIT])
                need(not output(["git", "status", "--porcelain"], cwd=src, env=env), "Fresh source is not clean")
            else:
                need(public_archive(archive, src) == inventory, "Unpacked public source differs")
            need(source_inventory(src, inventory) == inventory, "Fresh source files differ")
            flags = " ".join(["-ffile-prefix-map=" + str(src) + "=/usr/src/cath-native",
                              "-ffile-prefix-map=" + str(build) + "=/usr/src/cath-native-build",
                              "-fdebug-prefix-map=" + str(src) + "=/usr/src/cath-native",
                              "-fdebug-prefix-map=" + str(build) + "=/usr/src/cath-native-build"])
            argv = ["cmake", "-S", str(src), "-B", str(build), "-G", "Ninja"]
            argv += ["-D" + key + "=" + value for key, value in {**PROFILE, **BUILD_OPTIONS}.items()]
            argv += ["-DCMAKE_C_COMPILER=/usr/bin/gcc", "-DCMAKE_CXX_COMPILER=/usr/bin/g++",
                     "-DCMAKE_C_FLAGS=" + flags, "-DCMAKE_CXX_FLAGS=" + flags]
            execute("configure", argv)
            if archive is not None:
                # The public ZIP omits .git. Supply only the exact generated
                # version metadata observed from the verified native commit;
                # do not modify any distributed source or functional option.
                version = build / "version.cpp"
                run["archive_version_metadata"] = {"generated_before": file_pin(version),
                                                   "source": "pinned commit's generated version.cpp"}
                version.write_text(VERSION_SOURCE)
                need(file_pin(version)["sha256"] == VERSION_SOURCE_SHA, "Generated version metadata differs")
                run["archive_version_metadata"]["supplied_after"] = file_pin(version)
            cache = parse_cache(build / "CMakeCache.txt")
            need(all(cache.get(key) == value for key, value in {**PROFILE, **BUILD_OPTIONS}.items()), "Configured profile differs")
            compile_rows = json.loads((build / "compile_commands.json").read_text())
            rpc_commands = [r["command"] for r in compile_rows if r["file"].endswith("/wallet_rpc_server.cpp")]
            need(len(rpc_commands) == 1 and "-DCATH_STAKING_HEIGHT=10000ULL" in rpc_commands[0], "Staking compile constant differs")
            need(not any("-D" + key + "=1" in rpc_commands[0] for key, value in PROFILE.items() if value == "OFF"), "Unexpected lab compile flag")
            schedule = [r["command"] for r in compile_rows if r["file"].endswith("/cath_pq_release_schedule.cpp")]
            need(len(schedule) == 1 and "-DCATH_PQ_LINK_HEIGHT=4657ULL" in schedule[0], "PQ linked height differs")
            for name in ("CMakeCache.txt", "compile_commands.json", "version.cpp", "build.ninja"):
                shutil.copyfile(build / name, evidence / (label + "-" + name))
            execute("build", ["cmake", "--build", str(build), "--target", "wallet_rpc_server", "--parallel", str(args.jobs)])
            binary = build / "bin/cath-wallet-rpc-regtest"
            run["binary"] = {"relative_path": str(binary.relative_to(stage)), **file_pin(binary)}
            execute("readelf", ["readelf", "-W", "-h", "-l", "-d", "-n", str(binary)])
            elf = (evidence / (label + "-readelf.log")).read_text()
            need("(RPATH)" not in elf and "(RUNPATH)" not in elf, "Unexpected runtime search path")
            need("GNU_RELRO" in elf and "BIND_NOW" in elf, "Required linker hardening missing")
            need(not re.search(r"GNU_STACK[^\n]*RWE", elf), "Executable stack found")
            need(source_inventory(src, inventory) == inventory, "Build modified source")
            run["finished_utc"] = now()

        after = toolchain_snapshot()
        write_json(evidence / "toolchain-after.json", after)
        need(after == toolchain, "Installed toolchain changed during builds")
        if source is not None:
            need(source_inventory(source) == inventory and not output(["git", "status", "--porcelain"], cwd=source), "Retained source changed")
        left, right = [row["binary"] for row in receipt["runs"]]
        receipt["reproducible_same_host_two_builddirs"] = left["sha256"] == right["sha256"] and left["bytes"] == right["bytes"]
        need(receipt["reproducible_same_host_two_builddirs"], "Independent build outputs differ; retain both for comparison")
        receipt["status"] = "passed"
    except Exception as error:
        receipt.update(status="failed", failure_type=type(error).__name__, failure_message=str(error))
        raise
    finally:
        receipt["finished_utc"] = now()
        write_json(evidence / "rebuild.json", receipt)
        print(json.dumps({"status": receipt["status"], "receipt": str(evidence / "rebuild.json"), **file_pin(evidence / "rebuild.json")}), flush=True)


if __name__ == "__main__":
    main()
