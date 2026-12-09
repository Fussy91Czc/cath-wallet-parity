"""Build and qualify the *components* of an unpublished Windows 1.0.34 candidate.

Run with native Windows Python against an empty, dedicated build root containing
the pinned public source, source manifest and public .31 ZIP. This script never
starts the normal wallet, opens a wallet, alters Windows security, or publishes.
It deliberately does not convert component checks into normal-upgrade approval.
"""
from __future__ import annotations

import argparse
import copy
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import sys
import time
import zipfile

SOURCE_COMMIT = "0216ee347155699b2cfe88f0766c66857ae84d78"
MANIFEST_SHA = "cfca973ad0537ab614d3b49b83ca6f0c28f98fcc83e4321a5d87417221e4b012"
BASELINE_NAME = "CATH-Wallet-1.0.31-Windows-x64.zip"
BASELINE_SHA = "bea6af574d124b32a1a2f2fc05716170587554d154c588bd8a262eb23ada166c"
BASELINE_SIZE = 123369653
PACKAGE_NAME = "CATH-Wallet-1.0.34-Windows-x64.zip"
GUI_MEMBER = "CATH-Wallet/cath-wallet.exe"
RPC_MEMBER = "CATH-Wallet/cath-wallet-rpc.exe"
RPC_SHA = "aff701de6878c6197d124e51abb7bba518f0df778242ef77f5516165a5fd1321"


def sha(path):
    with Path(path).open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def verify_source(root):
    manifest_path = root / "source-manifest.json"
    require(sha(manifest_path) == MANIFEST_SHA, "Source manifest hash mismatch")
    manifest = json.loads(manifest_path.read_bytes())
    entries = manifest["files"]
    require(len(entries) == 615, "Unexpected source count")
    expected = set()
    total = 0
    for entry in entries:
        relative = PurePosixPath(entry["path"])
        require(not relative.is_absolute() and ".." not in relative.parts
                and relative.parts[:2] == ("wallet", "android"), "Unexpected source path")
        path = root / "source" / relative
        data = path.read_bytes()
        require(not path.is_symlink() and len(data) == entry["bytes"]
                and hashlib.sha256(data).hexdigest() == entry["sha256"], "Source content mismatch")
        blob = hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest()
        require(blob == entry["git_blob"], "Source Git blob mismatch")
        expected.add(relative.as_posix())
        total += len(data)
    actual = {p.relative_to(root / "source").as_posix()
              for p in (root / "source/wallet/android").rglob("*") if p.is_file()}
    require(actual == expected, "Source inventory mismatch")
    return {"files": len(entries), "bytes": total, "sha256": MANIFEST_SHA,
            "all_source_bytes_and_git_blobs_match": True,
            "manifest_original_source_commit": manifest["source_commit"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--mingw-prefix", required=True, type=Path)
    args = parser.parse_args()
    require(sys.platform == "win32", "Native Windows Python is required")
    root = args.root.resolve()
    prefix = args.mingw_prefix.resolve()
    tool = prefix / "bin"
    require(root.is_dir(), "Prepared build root missing")
    require(not (root / "build").exists() and not (root / "package").exists(),
            "Refusing to overwrite an existing build or package")
    require(not (root / PACKAGE_NAME).exists(), "Candidate already exists")
    source_before = verify_source(root)
    baseline = root / BASELINE_NAME
    require(baseline.stat().st_size == BASELINE_SIZE and sha(baseline) == BASELINE_SHA,
            "Public baseline digest mismatch")
    require("project(CathWallet VERSION 1.0.34" in
            (root / "source/wallet/android/CMakeLists.txt").read_text(), "Source version mismatch")

    # No secrets are passed to compilers or tests. Do not repurpose HOME or the
    # user's profile variables. Selected tests use temporary synthetic fixtures;
    # the payment-profile test explicitly isolates its own Qt settings.
    env = {k: v for k, v in os.environ.items()
           if not k.upper().startswith(("GITHUB", "GH_", "ACTIONS_", "AWS_", "AZURE_", "QT_", "QML"))
           and not any(part in k.upper() for part in ("TOKEN", "SECRET", "CREDENTIAL"))
           and k.upper() not in {"SSH_AUTH_SOCK", "SSH_AGENT_PID", "GIT_ASKPASS", "MSI_ENDPOINT",
                                "IDENTITY_ENDPOINT", "IDENTITY_HEADER", "PSMODULEPATH"}}
    env["PATH"] = str(tool) + ";" + os.environ["SystemRoot"] + "\\System32;" + os.environ["SystemRoot"]
    env.update(QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software", QML_DISABLE_DISK_CACHE="1")
    scratch = root / "temporary"
    scratch.mkdir()
    env["TEMP"] = env["TMP"] = str(scratch)
    steps = []

    def run(command, label, timeout=300, child_env=None):
        started = time.monotonic()
        log_path = root / (label + ".log")
        with log_path.open("xb") as log:
            process = subprocess.run(list(map(str, command)), cwd=root, env=child_env or env,
                                     stdout=log, stderr=subprocess.STDOUT, timeout=timeout)
        record = {"name": label, "exit_code": process.returncode,
                  "elapsed_seconds": round(time.monotonic() - started, 3),
                  "log_sha256": sha(log_path)}
        steps.append(record)
        (root / "build-progress.json").write_text(json.dumps({"steps": steps}, indent=2) + "\n")
        print(json.dumps(record), flush=True)
        require(process.returncode == 0, label + " failed; retained the exact log")

    versions = {}
    for name, options in [("cmake.exe", ["--version"]), ("ninja.exe", ["--version"]),
                          ("g++.exe", ["--version"]), ("qmake6.exe", ["-query", "QT_VERSION"]),
                          ("openssl.exe", ["version"])]:
        executable = tool / name
        result = subprocess.run([str(executable), *options], env=env, capture_output=True,
                                timeout=15, check=True)
        versions[name] = {"version": result.stdout.decode(errors="replace").splitlines()[0],
                          "sha256": sha(executable)}
    flags = ["-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_MAKE_PROGRAM=" + (tool / "ninja.exe").as_posix(),
             "-DCMAKE_C_COMPILER=" + (tool / "gcc.exe").as_posix(),
             "-DCMAKE_CXX_COMPILER=" + (tool / "g++.exe").as_posix(),
             "-DCMAKE_RC_COMPILER=" + (tool / "windres.exe").as_posix(),
             "-DCMAKE_PREFIX_PATH=" + prefix.as_posix(), "-DOPENSSL_ROOT_DIR=" + prefix.as_posix(),
             "-DSODIUM_INCLUDE_DIR=" + (prefix / "include").as_posix(),
             "-DSODIUM_LIBRARY=" + (prefix / "lib/libsodium.dll.a").as_posix(),
             "-DCATH_WALLET_PQ_MAINNET_CANDIDATE=ON", "-DCATH_WALLET_PQ_MAINNET_RELEASE=ON",
             "-DCATH_PQ_RELEASE_HEIGHT=4657", "-DCATH_WALLET_PQ_MIGRATION_LAB=OFF",
             "-DCATH_WALLET_PQ_STAKE_LAB=OFF", "-DCATH_WALLET_PQ_BACKUP_LAB=OFF",
             "-DCATH_EXPERIMENTAL_CHAIN_SNAPSHOT=OFF", "-DBUILD_TESTING=ON"]
    run([tool / "cmake.exe", "-S", root / "source/wallet/android", "-B", root / "build",
         "-G", "Ninja", *flags], "configure")
    targets = ["cath-wallet", "test-walletrelease", "test-pq-policy", "test-pq-migration-journal",
               "test-pq-migration-scan", "test-pq-payment-profile", "test-pq-dormant-ui"]
    run([tool / "cmake.exe", "--build", root / "build", "--target", *targets, "--parallel", "3"],
        "build", timeout=2400)
    pattern = "^(wallet-release-channels|pq-profile-policy|pq-migration-journal|pq-migration-scan|pq-profile-signatures|pq-dormant-ui-three-languages)$"
    run([tool / "ctest.exe", "--test-dir", root / "build", "--output-on-failure",
         "--no-tests=error", "-R", pattern], "targeted-tests")
    run([tool / "cmake.exe", "-S", root / "source/wallet/android/tests/public_migration_mock",
         "-B", root / "backend-build", "-G", "Ninja", *flags[:8]], "backend-configure")
    run([tool / "cmake.exe", "--build", root / "backend-build", "--parallel", "3"], "backend-build")
    run([tool / "ctest.exe", "--test-dir", root / "backend-build", "--output-on-failure",
         "--no-tests=error"], "backend-tests")
    cache = (root / "build/CMakeCache.txt").read_text()
    required = {"CATH_WALLET_PQ_MAINNET_CANDIDATE:BOOL=ON", "CATH_WALLET_PQ_MAINNET_RELEASE:BOOL=ON",
                "CATH_PQ_RELEASE_HEIGHT:STRING=4657", "CATH_EXPERIMENTAL_CHAIN_SNAPSHOT:BOOL=OFF",
                "CATH_WALLET_PQ_MIGRATION_LAB:BOOL=OFF", "CATH_WALLET_PQ_STAKE_LAB:BOOL=OFF",
                "CATH_WALLET_PQ_BACKUP_LAB:BOOL=OFF"}
    require(required.issubset(set(cache.splitlines())), "Actual CMake production profile mismatch")
    require("mainnet_staking_height = 10000;" in
            (root / "source/wallet/android/cath_pq_schedule.h").read_text(), "Staking schedule mismatch")
    source_after = verify_source(root)
    require(source_after == source_before, "Build modified source")
    gui = (root / "build/cath-wallet.exe").read_bytes()
    gui_sha = hashlib.sha256(gui).hexdigest()
    package = root / PACKAGE_NAME
    changed = []
    notices = 0
    with zipfile.ZipFile(baseline) as old, zipfile.ZipFile(package, "x", compression=zipfile.ZIP_DEFLATED,
                                                        compresslevel=6) as new:
        require(len(old.namelist()) == len(set(old.namelist())), "Duplicate baseline member")
        require(hashlib.sha256(old.read(RPC_MEMBER)).hexdigest() == RPC_SHA, "Native RPC mismatch")
        require(GUI_MEMBER in old.namelist(), "GUI missing from baseline")
        for entry in old.infolist():
            data = gui if entry.filename == GUI_MEMBER else old.read(entry)
            new.writestr(copy.copy(entry), data)
    with zipfile.ZipFile(baseline) as old, zipfile.ZipFile(package) as new:
        require(old.namelist() == new.namelist(), "Package member inventory changed")
        for entry in old.infolist():
            new_entry = new.getinfo(entry.filename)
            require(entry.external_attr == new_entry.external_attr and entry.is_dir() == new_entry.is_dir(),
                    "Package member metadata changed")
            data = new.read(entry.filename)
            if old.read(entry.filename) != data:
                changed.append(entry.filename)
            if re.search(r"license|licence|notice|copyright", entry.filename, re.I) and not entry.is_dir():
                notices += 1
            relative = PurePosixPath(entry.filename)
            require(not relative.is_absolute() and ".." not in relative.parts
                    and relative.parts[0] == "CATH-Wallet", "Unexpected package path")
            target = root / "package" / relative
            if entry.is_dir():
                target.mkdir(parents=True, exist_ok=True)
            else:
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(data)
        entries = len(old.infolist())
    require(changed == [GUI_MEMBER], "Unexpected runtime/package change")
    app = root / "package/CATH-Wallet"
    version_env = dict(env)
    version_env["PATH"] = str(app) + ";" + os.environ["SystemRoot"] + "\\System32;" + os.environ["SystemRoot"]
    # QCommandLineParser exits for --version before wallet/settings constructors.
    run([app / "cath-wallet.exe", "--version"], "packaged-version", 30, version_env)
    require("1.0.34" in (root / "packaged-version.log").read_text(errors="replace"), "Wrong packaged version")
    receipt = {"schema": "cath-windows-candidate-build-v1", "version": "1.0.34", "status": "built",
               "source_commit": SOURCE_COMMIT, "source_manifest": source_after,
               "source_before_and_after_identical": True, "source_archive_sha256": sha(root / "public-source.tar.gz"),
               "baseline": {"name": BASELINE_NAME, "sha256": BASELINE_SHA, "bytes": BASELINE_SIZE},
               "toolchain": versions, "steps": steps, "targets": targets, "test_filter": pattern,
               "production_profile": {"public_pq_height": 4657, "staking_height": 10000,
                                      "lab_flags": False, "experimental_snapshot": False, "build_type": "Release"},
               "package": {"name": PACKAGE_NAME, "bytes": package.stat().st_size, "sha256": sha(package),
                           "gui_sha256": gui_sha, "native_rpc_sha256": RPC_SHA,
                           "entries": entries, "changed_paths": changed, "preserved_license_notice_files": notices,
                           "other_payload_bytes_and_attributes_identical": True},
               "normal_gui_test": "pending", "publication_performed": False,
               "antivirus_clearance_claimed": False, "native_rebuilt": False,
               "real_wallet_access": False, "real_transaction_signing_or_relay": False,
               "reproducible_binary_claimed": False,
               "scope": "Native Windows component tests and package identity only; normal GUI and updater qualification remain blocked by the documented public baseline SmartScreen warning."}
    (root / "windows-134-build.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print(json.dumps({"status": "built", "package": receipt["package"], "normal_gui_test": "pending"}), flush=True)


if __name__ == "__main__":
    main()
