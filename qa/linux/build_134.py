#!/usr/bin/env python3
"""Build both Linux 1.0.34 GUI profiles in a retained Debian 11 build root.

Creates an exclusive work directory. Existing sources, binaries and runtime
libraries are never overwritten. Network use is limited to the public source
checkout; compiler/tests run in a private network namespace. No user wallet is
opened, and no native RPC is built or executed by this script.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time

SOURCE_COMMIT = "0216ee347155699b2cfe88f0766c66857ae84d78"
SOURCE_TREE = "c9659352cb61de7afa35e0ee51c6b4cd139de0ba"
REPOSITORY = "https://github.com/Fussy91Czc/cath-wallet-parity.git"


def sha(path):
    h = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rootfs", type=Path, required=True)
    args = parser.parse_args()
    rootfs = args.rootfs.resolve(strict=True)
    assert (rootfs / "etc/debian_version").read_text().strip().startswith("11.")
    stage = Path(tempfile.mkdtemp(prefix="cath134-", dir=rootfs / "work"))
    guest = "/" + stage.relative_to(rootfs).as_posix()
    logs = stage / "logs"
    logs.mkdir()
    receipt = {"schema": "cath-linux-134-build-v1", "status": "running",
               "source_commit": SOURCE_COMMIT, "stages": [], "work_directory": str(stage),
               "native_rpc_built_or_executed": False, "user_wallet_access": False}

    def save():
        (stage / "build-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")

    def run(name, command, timeout=1200):
        started = time.monotonic()
        log = logs / (name + ".log")
        with log.open("xb") as output:
            result = subprocess.run(command, stdout=output, stderr=subprocess.STDOUT, timeout=timeout)
        row = {"name": name, "command": command, "exit_code": result.returncode,
               "seconds": round(time.monotonic() - started, 3), "log": log.name,
               "log_sha256": sha(log)}
        receipt["stages"].append(row)
        save()
        print(json.dumps({"stage": name, "exit_code": result.returncode, "seconds": row["seconds"]}), flush=True)
        if result.returncode:
            print(log.read_text(errors="replace")[-5000:], flush=True)
            raise RuntimeError(name + " failed")
        return log

    for subdir in ("qa-home", "config", "data", "cache", "tmp", "runtime", "artifacts"):
        (stage / subdir).mkdir(mode=0o700)
    env = ["PATH=/opt/cmake/bin:/opt/qt/bin:/usr/bin:/bin", "LANG=C.UTF-8", "LC_ALL=C.UTF-8",
           "LD_LIBRARY_PATH=/opt/qt/lib", "QT_QPA_PLATFORM=offscreen", "QT_QUICK_BACKEND=software",
           "XDG_CONFIG_HOME=" + guest + "/config",
           "XDG_DATA_HOME=" + guest + "/data", "XDG_CACHE_HOME=" + guest + "/cache",
           "TMPDIR=" + guest + "/tmp", "XDG_RUNTIME_DIR=" + guest + "/runtime"]
    prefix = ["sudo", "-n", "unshare", "--net", "chroot", str(rootfs), "/usr/bin/env", "-i", *env]
    save()
    print(json.dumps({"work_directory": str(stage)}), flush=True)
    try:
        source = stage / "source"
        run("source-clone", ["git", "clone", "--filter=blob:none", "--single-branch", "--no-checkout", REPOSITORY, str(source)])
        run("source-checkout", ["git", "-C", str(source), "checkout", "--detach", SOURCE_COMMIT])
        actual = subprocess.check_output(["git", "-C", str(source), "rev-parse", "HEAD:wallet/android"], text=True).strip()
        assert actual == SOURCE_TREE, (actual, SOURCE_TREE)
        entries = []
        for line in subprocess.check_output(["git", "-C", str(source), "ls-tree", "-r", SOURCE_COMMIT, "wallet/android"], text=True).splitlines():
            metadata, path = line.split("\t", 1)
            mode, kind, oid = metadata.split()
            assert kind == "blob" and mode in ("100644", "100755")
            file = source / path
            data = file.read_bytes()
            assert hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest() == oid
            entries.append({"path": path, "mode": mode, "git_blob": oid, "bytes": len(data), "sha256": sha(file)})
        assert len(entries) == 615
        manifest = stage / "source-manifest.json"
        manifest.write_text(json.dumps({"commit": SOURCE_COMMIT, "tree": actual, "files": entries}, indent=2) + "\n")
        receipt["source_manifest"] = {"path": manifest.name, "sha256": sha(manifest), "files": len(entries), "tree": actual}
        tools = {}
        for name, command in (("compiler", ["g++", "--version"]), ("cmake", ["cmake", "--version"]),
                              ("ninja", ["ninja", "--version"]), ("libc", ["getconf", "GNU_LIBC_VERSION"])):
            tools[name] = run("tool-" + name, prefix + command, 60).read_text().strip()
        tools["qt_version_config"] = (rootfs / "opt/qt/lib/cmake/Qt6Core/Qt6CoreConfigVersion.cmake").read_text()
        for name, path in (("openssl_crypto", rootfs / "work/cath122/openssl/lib/libcrypto.a"),
                           ("openssl_header", rootfs / "work/cath122/openssl/include/openssl/opensslv.h"),
                           ("sodium", rootfs / "usr/lib/x86_64-linux-gnu/libsodium.so"),
                           ("qt_core", rootfs / "opt/qt/lib/libQt6Core.so.6")):
            tools[name] = {"sha256": sha(path), "bytes": path.stat().st_size}
        receipt["toolchain"] = tools
        flags = ["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_PREFIX_PATH=/opt/qt", "-DBUILD_TESTING=ON",
                 "-DCATH_WALLET_PQ_MAINNET_CANDIDATE=ON", "-DCATH_WALLET_PQ_MAINNET_RELEASE=ON",
                 "-DCATH_PQ_RELEASE_HEIGHT=4657", "-DCATH_EXPERIMENTAL_CHAIN_SNAPSHOT=OFF",
                 "-DOPENSSL_ROOT_DIR=/work/cath122/openssl", "-DOPENSSL_USE_STATIC_LIBS=TRUE",
                 "-DOPENSSL_INCLUDE_DIR=/work/cath122/openssl/include",
                 "-DOPENSSL_CRYPTO_LIBRARY=/work/cath122/openssl/lib/libcrypto.a",
                 "-DOPENSSL_SSL_LIBRARY=/work/cath122/openssl/lib/libssl.a",
                 "-DCMAKE_EXE_LINKER_FLAGS=-Wl,--exclude-libs,libcrypto.a"]
        targets = ["cath-wallet", "test-pq-policy", "test-pq-payment-profile", "test-pq-migration-scan",
                   "test-pq-migration-journal", "test-pq-dormant-ui", "test-walletrelease"]
        receipt["profiles"] = {}
        for profile, legacy in (("legacy", "ON"), ("portable", "OFF")):
            build = guest + "/build-" + profile
            run(profile + "-configure", prefix + ["cmake", "-S", guest + "/source/wallet/android", "-B", build,
                                                  "-DCATH_LINUX_LEGACY=" + legacy, *flags])
            run(profile + "-build", prefix + ["cmake", "--build", build, "--parallel", "4", "--target", *targets])
            run(profile + "-tests", prefix + ["ctest", "--test-dir", build, "--output-on-failure", "--no-tests=error", "-R",
                "^(pq-profile-policy|pq-profile-signatures|pq-migration-scan|pq-migration-journal|pq-dormant-ui-three-languages|wallet-release-channels)$"], 180)
            binary = stage / ("build-" + profile) / "cath-wallet"
            receipt["profiles"][profile] = {"path": str(binary.relative_to(stage)), "sha256": sha(binary),
                                           "bytes": binary.stat().st_size, "legacy": legacy == "ON"}
            run(profile + "-elf-version", prefix + ["readelf", "--version-info", build + "/cath-wallet"], 30)
            cache = (stage / ("build-" + profile) / "CMakeCache.txt").read_text()
            assert "CMAKE_PROJECT_VERSION:STATIC=1.0.34" in cache
            assert "CATH_LINUX_LEGACY:BOOL=" + legacy in cache
            receipt["profiles"][profile]["cmake_cache_sha256"] = sha(stage / ("build-" + profile) / "CMakeCache.txt")
        mock = guest + "/build-migration-mock"
        run("mock-configure", prefix + ["cmake", "-S", guest + "/source/wallet/android/tests/public_migration_mock",
            "-B", mock, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_PREFIX_PATH=/opt/qt"])
        run("mock-build", prefix + ["cmake", "--build", mock, "--parallel", "4"])
        run("mock-tests", prefix + ["ctest", "--test-dir", mock, "--output-on-failure", "--no-tests=error"], 180)
        assert not subprocess.check_output(["git", "-C", str(source), "status", "--porcelain"], text=True).strip()
        receipt["status"] = "passed"
    except Exception as error:
        receipt["status"] = "failed"
        receipt["error"] = type(error).__name__ + ": " + str(error)
        save()
        raise
    save()
    print(json.dumps(receipt, indent=2), flush=True)


if __name__ == "__main__":
    main()
