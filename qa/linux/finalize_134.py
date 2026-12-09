#!/usr/bin/env python3
"""Relink the qualified low-ABI GUIs without build-machine library paths.

Preserves the original build receipt and logs, and requires their recorded
binary and source identities. New evidence is written to separate files.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import time


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--stage", type=Path, required=True)
    p.add_argument("--rootfs", type=Path, required=True)
    args = p.parse_args()
    stage, rootfs = args.stage.resolve(strict=True), args.rootfs.resolve(strict=True)
    guest = "/" + stage.relative_to(rootfs).as_posix()
    original = json.loads((stage / "build-receipt.json").read_text())
    assert original["status"] == "passed"
    assert not (stage / "finalized-build.json").exists()
    result = {"schema": "cath-linux-134-finalized-build-v1", "status": "running",
              "source_commit": original["source_commit"], "original_build_receipt_sha256": sha(stage / "build-receipt.json"),
              "profiles": {}, "stages": [], "source_changes": False, "native_rpc_changes": False}
    def save():
        (stage / "finalized-build.json").write_text(json.dumps(result, indent=2) + "\n")
    def run(name, command):
        log = stage / "logs" / ("finalized-" + name + ".log")
        start = time.monotonic()
        with log.open("xb") as output:
            process = subprocess.run(command, stdout=output, stderr=subprocess.STDOUT, timeout=180)
        result["stages"].append({"name": name, "command": command, "exit_code": process.returncode,
                                 "seconds": round(time.monotonic() - start, 3), "log": log.name, "sha256": sha(log)})
        save()
        if process.returncode:
            raise RuntimeError(name + ": " + log.read_text(errors="replace")[-3000:])
    prefix = ["sudo", "-n", "unshare", "--net", "chroot", str(rootfs), "/usr/bin/env", "-i",
              "PATH=/opt/cmake/bin:/opt/qt/bin:/usr/bin:/bin", "LANG=C.UTF-8", "LC_ALL=C.UTF-8", "LD_LIBRARY_PATH=/opt/qt/lib",
              "QT_QPA_PLATFORM=offscreen", "QT_QUICK_BACKEND=software",
              "XDG_CONFIG_HOME=" + guest + "/config", "XDG_DATA_HOME=" + guest + "/data", "XDG_CACHE_HOME=" + guest + "/cache",
              "TMPDIR=" + guest + "/tmp", "XDG_RUNTIME_DIR=" + guest + "/runtime"]
    try:
        assert not subprocess.check_output(["git", "-C", str(stage / "source"), "status", "--porcelain"], text=True).strip()
        for profile in ("legacy", "portable"):
            binary = stage / original["profiles"][profile]["path"]
            assert sha(binary) == original["profiles"][profile]["sha256"]
            build = guest + "/build-" + profile
            run(profile + "-configure", prefix + ["cmake", "-S", guest + "/source/wallet/android", "-B", build, "-DCMAKE_SKIP_RPATH=ON"])
            run(profile + "-relink", prefix + ["cmake", "--build", build, "--parallel", "4", "--target", "cath-wallet", "test-pq-policy",
                "test-pq-payment-profile", "test-pq-migration-scan", "test-pq-migration-journal", "test-pq-dormant-ui", "test-walletrelease"])
            run(profile + "-tests", prefix + ["ctest", "--test-dir", build, "--output-on-failure", "--no-tests=error", "-R",
                "^(pq-profile-policy|pq-profile-signatures|pq-migration-scan|pq-migration-journal|pq-dormant-ui-three-languages|wallet-release-channels)$"])
            dynamic = subprocess.check_output(["readelf", "-d", str(binary)], text=True)
            assert not re.search(r"RPATH|RUNPATH|NEEDED.*libcrypto", dynamic)
            result["profiles"][profile] = {"path": str(binary.relative_to(stage)), "sha256": sha(binary), "bytes": binary.stat().st_size,
                "legacy": profile == "legacy", "rpath_absent": True, "cmake_cache_sha256": sha(binary.parent / "CMakeCache.txt")}
        result["status"] = "passed"
    except Exception as error:
        result["status"] = "failed"
        result["error"] = type(error).__name__ + ": " + str(error)
        save()
        raise
    save()
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
