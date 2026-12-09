#!/usr/bin/env python3
"""Prepare a new Debian 13 QA root; never install/execute a CATH package.

The public .31 DEB is read only for its pinned control metadata. Debian runtime
dependencies and Xvfb are installed into a fresh user/mount/PID namespace root
from signature-checked official Debian archives. No host package installation,
wallet access, antivirus configuration or release publication is performed.
"""
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import tempfile
import time

PARENT = Path("/home/sentinelx/lajkto-engine")
BASELINE = Path("/mnt/d/LajkTo/Dev/CATH-PQ-1.2.0-4657/CATH-Wallet-1.0.31-Linux-Official-prep.fLc7i4/CATH-Wallet-1.0.31-Debian13-amd64.deb")
BASE_SHA = "d1101ff63e52013a235faa6134f7f30bbd8aedf4e1fbc487aba29cd47796d91b"


def sha(path):
    with Path(path).open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def main():
    assert BASELINE.is_file() and BASELINE.stat().st_size == 8609568 and sha(BASELINE) == BASE_SHA
    result = subprocess.run(["dpkg-deb", "--ctrl-tarfile", str(BASELINE)], capture_output=True, check=True, timeout=30)
    with tarfile.open(fileobj=io.BytesIO(result.stdout)) as archive:
        members = archive.getmembers()
        assert {member.name.lstrip("./") for member in members} == {"", "control"}
        control = archive.extractfile(next(member for member in members if member.name.lstrip("./") == "control")).read().decode()
    depends = next(line.removeprefix("Depends: ") for line in control.splitlines() if line.startswith("Depends: "))
    packages = [item.strip().split(" ")[0] for item in depends.split(",")]
    assert all(re.fullmatch(r"[a-z0-9][a-z0-9+.-]*", name) for name in packages)
    packages.extend(["xvfb", "fonts-dejavu-core"])
    packages = sorted(set(packages))
    keyring = Path("/usr/share/keyrings/debian-archive-keyring.gpg")
    debootstrap = Path("/usr/sbin/debootstrap")
    assert keyring.is_file() and debootstrap.is_file()
    help_text = subprocess.run([str(debootstrap), "--help"], capture_output=True, check=True, text=True, timeout=10).stdout
    check_signature = "--force-check-sig" if "--force-check-sig" in help_text else "--force-check-gpg"
    assert check_signature in help_text
    stage = Path(tempfile.mkdtemp(prefix="cath-debian13-134-root-", dir=PARENT))
    stage.chmod(0o700)
    (stage / "tmp").mkdir(mode=0o1777)
    root = stage / "trixie"
    root.mkdir()
    shutil.copyfile(__file__, stage / "prepare_debian13_134.py")
    (stage / "baseline-control.txt").write_text(control)
    receipt = {"schema": "cath-debian13-134-root-preparation-v1", "status": "running", "stage": str(stage),
               "root": str(root), "script_sha256": sha(__file__), "baseline": {"name": BASELINE.name, "bytes": 8609568, "sha256": BASE_SHA},
               "control_sha256": hashlib.sha256(control.encode()).hexdigest(), "runtime_packages": packages,
               "archive_keyring_sha256": sha(keyring), "debootstrap_sha256": sha(debootstrap),
               "cath_payload_extracted": False, "cath_payload_executed": False,
               "host_packages_installed": False, "security_controls_changed": False,
               "host_namespaces": {name: os.readlink("/proc/self/ns/" + name) for name in ("user", "mnt", "pid")}}
    script = 'mount --make-rprivate /\nmount --bind "$1/tmp" /tmp\nexport TMPDIR=/tmp\nshift\nexec "$@"\n'
    command = ["unshare", "--user", "--map-root-user", "--mount", "--pid", "--fork", "--mount-proc", "--kill-child=SIGKILL",
               "/bin/bash", "-euc", script, "qa-root-bootstrap", str(stage), str(debootstrap), "--variant=minbase",
               "--arch=amd64", check_signature, "--keyring=" + str(keyring), "--include=" + ",".join(packages),
               "trixie", str(root), "https://deb.debian.org/debian"]
    receipt["command"] = command
    def save():
        (stage / "receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    save()
    print(json.dumps({"stage": str(stage), "root": str(root)}), flush=True)
    environment = dict(os.environ, TMPDIR=str(stage / "tmp"), DEBIAN_FRONTEND="noninteractive", LC_ALL="C.UTF-8")
    started = time.monotonic()
    code = 1
    try:
        with (stage / "debootstrap.log").open("xb") as log:
            code = subprocess.run(command, env=environment, stdout=log, stderr=subprocess.STDOUT, timeout=3300).returncode
    except Exception as error:
        receipt["failure"] = {"type": type(error).__name__, "message": str(error)}
    receipt.update(exit_code=code, elapsed_seconds=round(time.monotonic() - started, 2),
                   log_sha256=sha(stage / "debootstrap.log"), status="passed" if code == 0 else "failed")
    if code == 0:
        receipt["os_release"] = (root / "etc/os-release").read_text()
        receipt["dpkg_status_sha256"] = sha(root / "var/lib/dpkg/status")
        receipt["xvfb_present"] = (root / "usr/bin/Xvfb").is_file()
        assert 'VERSION_ID="13"' in receipt["os_release"] and receipt["xvfb_present"]
    save()
    print(json.dumps({"status": receipt["status"], "stage": str(stage), "receipt_sha256": sha(stage / "receipt.json")}), flush=True)
    return code


if __name__ == "__main__":
    raise SystemExit(main())
