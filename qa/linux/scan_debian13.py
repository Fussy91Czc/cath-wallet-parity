#!/usr/bin/env python3
"""Read-only ClamAV scan of one exactly identified Debian 13 build artifact.

Run with the verified scanner and signed databases recorded in the accompanying
release evidence. This does not install services, change protection settings,
submit samples, execute the artifact, or classify the old Defender finding.
"""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess


def sha(path):
    value = hashlib.sha256()
    with path.open("rb") as handle:
        while chunk := handle.read(1024 * 1024):
            value.update(chunk)
    return value.hexdigest()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--scanner-root", type=Path, required=True)
    p.add_argument("--database", type=Path, required=True)
    p.add_argument("--input", type=Path, required=True)
    p.add_argument("--expected-sha256", required=True)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    source = args.input.resolve(strict=True)
    assert source.is_file() and not args.input.is_symlink(), "Expected a regular artifact"
    assert re.fullmatch(r"[a-f0-9]{64}", args.expected_sha256)
    assert sha(source) == args.expected_sha256, "Artifact differs from reviewed build"
    args.output.mkdir(mode=0o700, parents=False, exist_ok=False)
    temporary = args.output / "tmp"
    temporary.mkdir(mode=0o700)
    env = os.environ.copy()
    env.update(TMPDIR=str(temporary.resolve()),
               LD_LIBRARY_PATH=str((args.scanner_root / "usr/lib/x86_64-linux-gnu").resolve()))
    scanner = (args.scanner_root / "usr/bin/clamscan").resolve(strict=True)
    sigtool = (args.scanner_root / "usr/bin/sigtool").resolve(strict=True)
    database = args.database.resolve(strict=True)
    result = {"schema": "cath-debian13-clamav-scan-v1", "status": "running",
              "started_at_utc": datetime.now(timezone.utc).isoformat(),
              "artifact": {"name": source.name, "bytes": source.stat().st_size,
                           "sha256": args.expected_sha256},
              "payload_executed": False, "sample_submitted": False,
              "protection_settings_changed": False,
              "scanner_sha256": sha(scanner), "sigtool_sha256": sha(sigtool),
              "databases": []}
    try:
        version = subprocess.run([str(scanner), "--version", "--database=" + str(database)],
                                 env=env, capture_output=True, text=True, timeout=30)
        assert version.returncode == 0 and version.stdout.startswith("ClamAV 1.4.6/"), version.stderr
        result["engine_version"] = version.stdout.strip()
        for name in ("main.cvd", "daily.cvd", "bytecode.cvd"):
            path = database / name
            signature = subprocess.run([str(sigtool), "--info", str(path)], env=env,
                                       capture_output=True, text=True, timeout=60)
            assert signature.returncode == 0 and "Verification OK." in signature.stdout, name
            fields = {}
            for label in ("Build time", "Version", "Signatures", "Functionality level"):
                match = re.search(r"^" + label + r": (.+)$", signature.stdout, re.M)
                assert match, label
                fields[label] = match.group(1)
            result["databases"].append({"name": name, "bytes": path.stat().st_size,
                                        "sha256": sha(path), "signature_verified": True, **fields})
        flags = ["--database=" + str(database), "--allmatch=yes", "--scan-elf=yes",
                 "--scan-archive=yes", "--heuristic-alerts=yes", "--alert-exceeds-max=yes",
                 "--max-filesize=256M", "--max-scansize=512M", "--tempdir=" + str(temporary.resolve())]
        process = subprocess.run([str(scanner), *flags, str(source)], env=env,
                                 capture_output=True, text=True, timeout=600)
        output = process.stdout + process.stderr
        # Public logs identify the artifact without leaking workstation paths.
        output = output.replace(str(source), source.name).replace(str(database), "<signed-databases>")
        output = output.replace(str(temporary.resolve()), "<scan-temporary-directory>")
        (args.output / "clamscan.log").write_text(output, encoding="utf-8")
        result.update(exit_code=process.returncode, log_sha256=sha(args.output / "clamscan.log"),
                      scan_options=[item for item in flags if not item.startswith(("--database=", "--tempdir="))],
                      artifact_unchanged=sha(source) == args.expected_sha256)
        assert result["artifact_unchanged"], "Artifact changed during scanning"
        assert process.returncode == 0 and re.search(r"^Infected files:\s+0$", output, re.M), output[-3000:]
        assert not re.search(r"(^|\n).*\b(ERROR|WARNING|FOUND)\b", output), output[-3000:]
        result["status"] = "no-detection"
    except Exception as error:
        result.update(status="failed-or-incomplete", error_type=type(error).__name__, error=str(error))
        raise
    finally:
        result["finished_at_utc"] = datetime.now(timezone.utc).isoformat()
        (args.output / "scan.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(json.dumps(result, indent=2), flush=True)


if __name__ == "__main__":
    main()
