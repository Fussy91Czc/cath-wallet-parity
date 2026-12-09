#!/usr/bin/env python3
"""One-release VPS deployment, invoked only after the root's local evidence gate.

No package/GUI/RPC is executed. assets publishes three already transferred
archives and their checksum file; promote replaces one reviewed PHP page;
rollback restores its pinned backup only while the deployed page is unchanged.
All three modes use the same advisory deployment lock. No service/configuration,
host access policy, wallet data or existing release asset is modified.
"""
from __future__ import annotations

import argparse
import ast
from contextlib import contextmanager
from datetime import datetime, timezone
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import ssl
import stat
import subprocess
import sys
import urllib.request
import uuid

UPLOAD_BASE = Path("/var/lib/sentinelx/uploads")
STAGE_BASE = UPLOAD_BASE / "cath-linux-134-stage"
DOWNLOADS = Path("/www/cath/downloads")
FEED = Path("/www/cath/mainnet/index.php")
BASE_SHA = "352919625d0670ab1f05a4733516d3872cb5df6743bb04626513ad4ba1f1de7e"
BASE_BYTES = 48759
SOURCE_COMMIT = "0216ee347155699b2cfe88f0766c66857ae84d78"
SOURCE_TREE = "c9659352cb61de7afa35e0ee51c6b4cd139de0ba"
TAG = "cath-wallet-linux-v1.0.34"
STABLE = "cath-wallet-v1.0.27"
SUMS_NAME = "CATH-Wallet-1.0.34-Linux-SHA256SUMS.txt"
LICENSE_SHA = "b83af3a1c567ec82f50432281812897e7c6f982d4a0188cc6fbecd3e1441eb2b"
PACKAGES = {
    "CATH-Wallet-1.0.34-Ubuntu22.04-amd64.deb": (59840464, "a63d01f76170197a5a8dbee913086a85d94bf9edfbc8fb161b8ec7aadab3922a"),
    "CATH-Wallet-1.0.34-Linux-Legacy-Debian11-x86_64.tar.gz": (88222071, "51df7be16e78887746b43f8118a21f9fc507a866245dd616e920098cf0db5040"),
    "CATH-Wallet-1.0.34-Linux-x86_64.AppImage": (87955960, "8146ceca6f49e95199c2aa3e1ec95eae43b39ed166b877b6ef1e562e69e424fa"),
}
PROTECTED = {
    "/www/fussai/studio.php": "2a293cf577be05c878ab30258f26d63aaed24d3c3250fa36397e1ce9f58bb939",
    "/www/fussai/assets/studio.js": "ce31a11269c10da9146714353fef78255c85fe379ad9e76bc6cf8d45e03ac4d5",
    "/www/fussai/api/v1.php": "fc4e8a43cf7bf13c2b7e1398a80903f6e71d02cd2ef203479207204eaad8e83e",
    "/www/fussai/api/lib.php": "599ee8bb10c6ebde34dc4eb268d2a1d0eef7454df56e451a1f86acef60446cfa",
}
MAX_ASSET = 256 * 1024 * 1024
MAX_PAGE = 256 * 1024


def need(condition, message):
    if not condition:
        raise RuntimeError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def now():
    return datetime.now(timezone.utc).isoformat()


def safe_path(path, *, missing=False, directory=False):
    """Reject every symlink component, including the final component."""
    path = Path(path)
    need(path.is_absolute() and ".." not in path.parts, "Path must be absolute without parent traversal")
    cursor = Path(path.anchor)
    for index, part in enumerate(path.parts[1:], 1):
        cursor /= part
        try:
            mode = cursor.lstat().st_mode
        except FileNotFoundError:
            need(missing and index == len(path.parts) - 1, "Required path is missing")
            return path
        need(not stat.S_ISLNK(mode), "Symlinks are refused: " + str(cursor))
        if index < len(path.parts) - 1 or directory:
            need(stat.S_ISDIR(mode), "Expected a directory: " + str(cursor))
        else:
            need(stat.S_ISREG(mode), "Expected a regular file: " + str(cursor))
    return path


def fingerprint(info):
    return (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)


def snapshot(path, maximum=MAX_ASSET):
    path = safe_path(path)
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_CLOEXEC)
    try:
        before = os.fstat(fd)
        need(stat.S_ISREG(before.st_mode) and before.st_size <= maximum, "File is not regular or exceeds its bound")
        hashed, count = hashlib.sha256(), 0
        while chunk := os.read(fd, 1024 * 1024):
            count += len(chunk)
            need(count <= maximum, "File grew beyond its bound")
            hashed.update(chunk)
        attrs = {key: os.getxattr(fd, key).hex() for key in sorted(os.listxattr(fd))}
        need(fingerprint(before) == fingerprint(os.fstat(fd)) == fingerprint(path.lstat()), "File changed during verification")
        return {"sha256": hashed.hexdigest(), "bytes": count, "device": before.st_dev, "inode": before.st_ino,
                "uid": before.st_uid, "gid": before.st_gid, "mode": stat.S_IMODE(before.st_mode),
                "mtime_ns": before.st_mtime_ns, "ctime_ns": before.st_ctime_ns, "xattrs": attrs}
    finally:
        os.close(fd)


def read_pinned(path, expected, maximum):
    need(isinstance(expected, str) and re.fullmatch(r"[a-f0-9]{64}", expected), "Expected SHA-256 is missing")
    before = snapshot(path, maximum)
    need(before["sha256"] == expected, "Pinned input SHA-256 differs: " + str(path))
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_CLOEXEC)
    try:
        with os.fdopen(fd, "rb", closefd=False) as handle:
            data = handle.read(maximum + 1)
        need(len(data) <= maximum and digest(data) == expected and snapshot(path, maximum) == before,
             "Pinned input changed while reading")
        return data
    finally:
        os.close(fd)


def fsync_directory(path):
    safe_path(path, directory=True)
    fd = os.open(path, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def set_metadata(fd, metadata):
    current = os.fstat(fd)
    if (current.st_uid, current.st_gid) != (metadata["uid"], metadata["gid"]):
        os.fchown(fd, metadata["uid"], metadata["gid"])
    os.fchmod(fd, metadata["mode"])
    for name in os.listxattr(fd):
        if name not in metadata["xattrs"]:
            os.removexattr(fd, name)
    for name, value in metadata["xattrs"].items():
        if name not in os.listxattr(fd) or os.getxattr(fd, name).hex() != value:
            os.setxattr(fd, name, bytes.fromhex(value))
    os.utime(fd, None)


def identity(snapshot_value):
    return {key: snapshot_value[key] for key in ("uid", "gid", "mode", "xattrs")}


def write_exclusive(path, data, metadata=None):
    safe_path(path, missing=True)
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW | os.O_CLOEXEC, 0o600)
    try:
        with os.fdopen(fd, "wb", closefd=False) as handle:
            handle.write(data)
            handle.flush()
        if metadata is not None:
            set_metadata(fd, metadata)
        os.fsync(fd)
    finally:
        os.close(fd)
    fsync_directory(Path(path).parent)


def write_json(path, value):
    write_exclusive(path, (json.dumps(value, indent=2) + "\n").encode())


def copy_exclusive(source, target, expected, metadata):
    before = snapshot(source)
    need((before["bytes"], before["sha256"]) == expected, "Transferred archive bytes differ")
    safe_path(target, missing=True)
    source_fd = os.open(source, os.O_RDONLY | os.O_NOFOLLOW | os.O_CLOEXEC)
    target_fd = os.open(target, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW | os.O_CLOEXEC, 0o600)
    try:
        with os.fdopen(source_fd, "rb", closefd=False) as src, os.fdopen(target_fd, "wb", closefd=False) as dst:
            count = 0
            while chunk := src.read(1024 * 1024):
                count += len(chunk)
                need(count <= expected[0], "Transferred archive grew during copy")
                dst.write(chunk)
            dst.flush()
        need(count == expected[0] and snapshot(source) == before, "Transferred archive changed during copy")
        set_metadata(target_fd, metadata)
        os.fsync(target_fd)
    finally:
        os.close(source_fd)
        os.close(target_fd)
    copied = snapshot(target)
    need((copied["bytes"], copied["sha256"]) == expected and identity(copied) == identity(metadata), "Copied archive differs")


@contextmanager
def deployment_lock():
    safe_path(STAGE_BASE, directory=True)
    lock = STAGE_BASE / "deployment.lock"
    safe_path(lock, missing=True)
    fd = os.open(lock, os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW | os.O_CLOEXEC, 0o600)
    try:
        need(stat.S_ISREG(os.fstat(fd).st_mode) and os.fstat(fd).st_nlink == 1, "Unexpected deployment lock file")
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield
    finally:
        os.close(fd)


def protected_hashes():
    actual = {name: snapshot(Path(name), 16 * 1024 * 1024)["sha256"] for name in PROTECTED}
    need(actual == PROTECTED, "A protected FussAI file changed; deployment refused")
    return actual


def lint_php(data):
    result = subprocess.run(["php", "-l"], input=data, capture_output=True, timeout=30)
    need(result.returncode == 0, "PHP syntax validation failed")
    return {"exit_code": result.returncode, "stdout_sha256": digest(result.stdout), "stderr_sha256": digest(result.stderr)}


def cas_replace(path, data, before, metadata):
    """Atomic visibility; the caller holds the shared advisory deployment lock."""
    need(snapshot(path, MAX_PAGE) == before, "Page changed before preparation")
    temporary = path.parent / (".cath-linux-134-" + uuid.uuid4().hex + ".tmp")
    write_exclusive(temporary, data, metadata)
    try:
        prepared = snapshot(temporary, MAX_PAGE)
        need(prepared["sha256"] == digest(data) and identity(prepared) == identity(metadata), "Staged page differs")
        need(snapshot(path, MAX_PAGE) == before, "Page changed before atomic replacement")
        os.replace(temporary, path)
        fsync_directory(path.parent)
    finally:
        if temporary.exists():
            safe_path(temporary)
            temporary.unlink()
    after = snapshot(path, MAX_PAGE)
    need(after["sha256"] == digest(data) and identity(after) == identity(metadata), "Published page or metadata differs")
    return after


def sums_bytes():
    return "".join(sha + "  " + name + "\n" for name, (_, sha) in PACKAGES.items()).encode("ascii")


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, request, fp, code, message, headers, new_url):
        return None


def verify_public_assets():
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}), NoRedirect(),
        urllib.request.HTTPSHandler(context=ssl.create_default_context()))
    expected = {**PACKAGES, SUMS_NAME: (len(sums_bytes()), digest(sums_bytes()))}
    results = []
    for name, (size, sha) in expected.items():
        url = "https://lajkto.eu/cath/downloads/" + name
        request = urllib.request.Request(url, headers={"Accept-Encoding": "identity", "Cache-Control": "no-cache"})
        with opener.open(request, timeout=30) as response:
            need(response.status == 200 and response.geturl() == url and response.headers.get("Content-Encoding", "identity") == "identity",
                 "Unexpected public asset HTTP response")
            hashed, count = hashlib.sha256(), 0
            while chunk := response.read(1024 * 1024):
                count += len(chunk)
                need(count <= size, "Public asset exceeds reviewed size")
                hashed.update(chunk)
            need(count == size and hashed.hexdigest() == sha, "Public asset differs from the qualified archive")
            if response.headers.get("Content-Length") is not None:
                need(int(response.headers["Content-Length"]) == size, "Public asset Content-Length differs")
        results.append({"name": name, "url": url, "bytes": size, "sha256": sha, "http_status": 200})
    return results


def load_inputs(args):
    safe_path(args.stage, directory=True)
    need(args.stage == STAGE_BASE or args.stage.is_relative_to(STAGE_BASE), "Stage is outside the private release directory")
    for path in (args.manifest, args.transfers, args.root_review):
        need(path.is_relative_to(STAGE_BASE), "Control input is outside the private release directory")
    manifest = json.loads(read_pinned(args.manifest, args.manifest_sha256, 1024 * 1024))
    transfers = json.loads(read_pinned(args.transfers, args.transfers_sha256, 1024 * 1024))
    review = json.loads(read_pinned(args.root_review, args.root_review_sha256, 1024 * 1024))
    script = Path(__file__).absolute()
    script_data = read_pinned(script, review.get("script_sha256"), 256 * 1024)
    ast.parse(script_data.decode("utf-8"))
    need(review.get("schema") == "cath-linux-134-root-deployment-review-v1" and review.get("reviewer") == "/root"
         and review.get("status") == "passed" and review.get("local_evidence_gate") == "satisfied"
         and review.get("manifest_sha256") == args.manifest_sha256 and review.get("transfers_sha256") == args.transfers_sha256
         and review.get("candidate_sha256") == args.candidate_sha256
         and review.get("base_feed_sha256") == BASE_SHA and review.get("base_feed_bytes") == BASE_BYTES
         and review.get("source_commit") == SOURCE_COMMIT and review.get("source_tree") == SOURCE_TREE
         and re.fullmatch(r"[a-f0-9]{40}", review.get("qualified_commit", "")), "Root review is incomplete or describes other inputs")
    need(manifest.get("schema") == "cath-linux-134-preview-v1" and manifest.get("tag") == TAG
         and manifest.get("repository") == "Fussy91Czc/cath-wallet-parity" and manifest.get("version") == "1.0.34"
         and manifest.get("prerelease") is True and manifest.get("make_latest") is False
         and manifest.get("latest_stable_must_remain") == STABLE
         and manifest.get("source") == {"commit": SOURCE_COMMIT, "tree": SOURCE_TREE, "files": 615}
         and manifest.get("qualification", {}).get("status") == "passed", "Unqualified Linux manifest")
    rows = manifest.get("artifacts", [])
    need(len(rows) == 3 and {row["name"]: (row["bytes"], row["sha256"]) for row in rows} == PACKAGES
         and all(row["public_url"] == "https://lajkto.eu/cath/downloads/" + row["name"] for row in rows)
         and manifest.get("checksums_name") == SUMS_NAME, "Manifest describes other final packages")
    need(transfers.get("schema") == "cath-linux-134-private-transfers-v1" and transfers.get("publicly_linked") is False
         and len(transfers.get("transfers", [])) == 3, "Private transfer evidence is incomplete")
    sources = {}
    for row in transfers["transfers"]:
        name, path = row["filename"], Path(row["destination_path"])
        need(name in PACKAGES and name not in sources and path.name == name and path.is_relative_to(UPLOAD_BASE)
             and row.get("ok") is True and row.get("verified") is True
             and row.get("source_host") == "host_787ffe59f06146d8" and row.get("destination_host") == "host_0a6625431e644dbf"
             and (row["size"], row["sha256"]) == PACKAGES[name] and row.get("bytes_transferred") == row["size"],
             "Transfer evidence describes an unqualified destination or archive")
        sources[name] = path
    need(manifest.get("distribution") == {"mode": "linux_preview", "feed_changed_by_mirror_workflow": False,
         "windows_channel": "1.0.31", "android_channel": "1.0.34", "debian13_hold_retained": True},
         "Distribution boundaries changed")
    return review, sources


def candidate_bytes(args, before):
    need(args.candidate is not None and args.candidate.is_relative_to(STAGE_BASE), "Candidate must be in private release stage")
    data = read_pinned(args.candidate, args.candidate_sha256, MAX_PAGE)
    original = read_pinned(FEED, BASE_SHA, MAX_PAGE)
    need(before["sha256"] == BASE_SHA and before["bytes"] == BASE_BYTES, "Production page base changed")
    start, anchor = b'<section id="cath-wallet-linux-134">', b'<section id="cath-wallet-linux-133">'
    need(data.count(start) == data.count(anchor) == original.count(anchor) == 1 and start not in original,
         "Linux feed anchors differ")
    begin, end = data.index(start), data.index(anchor)
    need(begin < end and data[:begin] + data[end:] == original, "Page changes extend beyond the new Linux block")
    block = data[begin:end]
    expected_links = {"/cath/downloads/" + name for name in (*PACKAGES, SUMS_NAME)}
    expected_links.add("https://github.com/Fussy91Czc/cath-wallet-parity/releases/tag/" + TAG)
    links = re.findall(rb'href=["\']([^"\']+)["\']', block)
    need(len(links) == 5 and {link.decode("ascii") for link in links} == expected_links,
         "New section links differ from the qualified assets")
    need(data.count(b'id="cath-wallet-debian13-review"') == 1
         and not re.search(rb'href=["\'][^"\']*CATH-Wallet-[0-9.]+-Debian13-amd64\.deb', data), "Debian 13 hold changed")
    return data, lint_php(data)


def verify_github(review):
    ref = review.get("github_publication", {})
    path = Path(ref.get("path", ""))
    need(path.is_relative_to(STAGE_BASE), "GitHub publication receipt is outside release stage")
    receipt = json.loads(read_pinned(path, ref.get("sha256"), 1024 * 1024))
    need(receipt.get("schema") == "cath-linux-134-publication-v1" and receipt.get("published_preview") == TAG
         and receipt.get("workflow_commit") == review["qualified_commit"] and receipt.get("source_commit") == SOURCE_COMMIT
         and receipt.get("source_tree") == SOURCE_TREE and receipt.get("prerelease") is True
         and receipt.get("make_latest") is False and receipt.get("stable_latest_unchanged") == STABLE
         and receipt.get("source_feed_modified") is False, "GitHub mirror qualification is incomplete")
    expected = {**PACKAGES, SUMS_NAME: (len(sums_bytes()), digest(sums_bytes()))}
    rows = receipt.get("assets", [])
    mapped = {row["name"]: row for row in rows}
    need(len(rows) == len(mapped) == 5 and set(mapped) == set(expected) | {"CATH-Wallet-LICENSE.txt"}, "GitHub asset inventory differs")
    for name, (size, sha) in expected.items():
        need((mapped[name]["bytes"], mapped[name]["sha256"]) == (size, sha), "GitHub asset identity differs")
    need(mapped["CATH-Wallet-LICENSE.txt"]["sha256"] == LICENSE_SHA, "GitHub license differs")
    return {"path": str(path), "sha256": ref["sha256"], "release_id": receipt["release_id"], "workflow_commit": receipt["workflow_commit"]}


def publish_assets(args, sources, result):
    safe_path(DOWNLOADS, directory=True)
    # New package files inherit the corresponding public .33 file metadata;
    # the small checksum file uses the Ubuntu package's download-file metadata.
    templates = {name: snapshot(DOWNLOADS / name.replace("1.0.34", "1.0.33")) for name in PACKAGES}
    payloads = {**PACKAGES, SUMS_NAME: (len(sums_bytes()), digest(sums_bytes()))}
    result["assets"] = []
    for name, expected in payloads.items():
        target = DOWNLOADS / name
        safe_path(target, missing=True)
        if target.exists():
            actual = snapshot(target)
            need((actual["bytes"], actual["sha256"]) == expected, "Existing public release asset differs; refusing overwrite")
            reused = True
        else:
            temporary = DOWNLOADS / (".cath-linux-134-" + uuid.uuid4().hex + ".tmp")
            metadata = templates[name if name in PACKAGES else next(iter(PACKAGES))]
            if name in PACKAGES:
                copy_exclusive(sources[name], temporary, expected, metadata)
            else:
                write_exclusive(temporary, sums_bytes(), metadata)
            try:
                need((snapshot(temporary)["bytes"], snapshot(temporary)["sha256"]) == expected, "Prepared download differs")
                # link creates the final name atomically and fails if it exists.
                os.link(temporary, target, follow_symlinks=False)
                fsync_directory(DOWNLOADS)
            finally:
                safe_path(temporary)
                temporary.unlink()
            actual, reused = snapshot(target), False
            need((actual["bytes"], actual["sha256"]) == expected and identity(actual) == identity(metadata), "Published download differs")
        result["assets"].append({"name": name, "bytes": actual["bytes"], "sha256": actual["sha256"],
                                 "existing_identical_asset_reused": reused, "metadata": identity(actual)})
    result["public_assets"] = verify_public_assets()


def promote(args, review, run, result, before, data):
    result["github_publication"] = verify_github(review)
    for name, (size, sha) in {**PACKAGES, SUMS_NAME: (len(sums_bytes()), digest(sums_bytes()))}.items():
        actual = snapshot(DOWNLOADS / name)
        need((actual["bytes"], actual["sha256"]) == (size, sha), "A required origin asset is absent or changed")
    result["public_assets"] = verify_public_assets()
    backup = run / "index-before.php"
    write_exclusive(backup, read_pinned(FEED, BASE_SHA, MAX_PAGE), before)
    backup_identity = snapshot(backup, MAX_PAGE)
    need(backup_identity["sha256"] == BASE_SHA and identity(backup_identity) == identity(before), "Page backup differs")
    plan = {"schema": "cath-linux-134-vps-rollback-plan-v1", "prepared_at_utc": now(), "feed": str(FEED),
            "root_review_sha256": args.root_review_sha256, "manifest_sha256": args.manifest_sha256,
            "candidate_sha256": args.candidate_sha256, "candidate_bytes": len(data),
            "base_sha256": BASE_SHA, "base_bytes": BASE_BYTES,
            "backup": {"path": str(backup), **backup_identity}}
    plan_path = run / "rollback-plan.json"
    write_json(plan_path, plan)
    result["rollback_plan"] = {"path": str(plan_path), "sha256": snapshot(plan_path)["sha256"]}
    print(json.dumps({"rollback_plan": result["rollback_plan"]}), flush=True)
    result["feed_after"] = cas_replace(FEED, data, before, before)
    result["feed_changed"] = True


def rollback(args, result, before):
    need(args.rollback_plan is not None and args.rollback_plan.is_relative_to(STAGE_BASE), "Pinned rollback plan is required")
    plan = json.loads(read_pinned(args.rollback_plan, args.rollback_plan_sha256, 1024 * 1024))
    need(plan.get("schema") == "cath-linux-134-vps-rollback-plan-v1" and plan.get("feed") == str(FEED)
         and plan.get("root_review_sha256") == args.root_review_sha256 and plan.get("manifest_sha256") == args.manifest_sha256
         and plan.get("candidate_sha256") == args.candidate_sha256 and plan.get("base_sha256") == BASE_SHA
         and plan.get("base_bytes") == BASE_BYTES and before["sha256"] == args.candidate_sha256
         and before["bytes"] == plan.get("candidate_bytes"), "Rollback plan/current page differs; refusing overwrite")
    backup = Path(plan["backup"]["path"])
    need(backup.is_relative_to(STAGE_BASE) and backup.parent == args.rollback_plan.parent, "Unexpected backup path")
    actual = snapshot(backup, MAX_PAGE)
    need(actual == {key: value for key, value in plan["backup"].items() if key != "path"}, "Retained page backup changed")
    need(identity(before) == identity(actual), "Published page metadata changed after promotion; refusing rollback")
    data = read_pinned(backup, BASE_SHA, MAX_PAGE)
    need(len(data) == BASE_BYTES, "Retained backup length differs")
    result["php_lint"] = lint_php(data)
    result["rollback_plan"] = {"path": str(args.rollback_plan), "sha256": args.rollback_plan_sha256}
    result["feed_after"] = cas_replace(FEED, data, before, actual)
    result["feed_changed"] = True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("assets", "promote", "rollback"))
    for name in ("stage", "transfers", "manifest", "root-review"):
        parser.add_argument("--" + name, type=Path, required=True)
    for name in ("transfers-sha256", "manifest-sha256", "candidate-sha256", "root-review-sha256"):
        parser.add_argument("--" + name, required=True)
    parser.add_argument("--candidate", type=Path)
    parser.add_argument("--rollback-plan", type=Path)
    parser.add_argument("--rollback-plan-sha256")
    args = parser.parse_args()
    review, sources = load_inputs(args)
    with deployment_lock():
        run = args.stage / ("deployment-" + datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ-") + uuid.uuid4().hex[:12])
        run.mkdir(mode=0o700)
        fsync_directory(args.stage)
        result = {"schema": "cath-linux-134-vps-deployment-v1", "mode": args.mode, "status": "running",
                  "started_at_utc": now(), "run_directory": str(run), "qualified_commit": review["qualified_commit"],
                  "source_commit": SOURCE_COMMIT, "source_tree": SOURCE_TREE,
                  "manifest_sha256": args.manifest_sha256, "transfers_sha256": args.transfers_sha256,
                  "root_review_sha256": args.root_review_sha256, "script_sha256": review["script_sha256"],
                  "candidate_sha256": args.candidate_sha256, "feed": str(FEED), "feed_changed": False,
                  "package_payloads_executed": False, "wallet_data_accessed": False, "python_syntax": "passed",
                  "shipping_parser_check": "pending separate exact-client verification", "apache_error_log_check": "not performed"}
        print(json.dumps({"run_directory": str(run)}), flush=True)
        try:
            result["protected_before"] = protected_hashes()
            before = snapshot(FEED, MAX_PAGE)
            result["feed_before"] = before
            if args.mode == "rollback":
                rollback(args, result, before)
            else:
                data, result["php_lint"] = candidate_bytes(args, before)
                if args.mode == "assets":
                    publish_assets(args, sources, result)
                    need(snapshot(FEED, MAX_PAGE) == before, "Feed changed during asset-only publication")
                    result["feed_after"] = before
                else:
                    promote(args, review, run, result, before, data)
            result["protected_after"] = protected_hashes()
            result["status"] = "passed"
        except Exception as error:
            result.update(status="failed", failure_type=type(error).__name__, failure_message=str(error))
            raise
        finally:
            # Preserve the observed state even if replacement succeeded but a
            # later validation failed. A prepared rollback plan remains usable.
            try:
                result["feed_observed_at_finish"] = snapshot(FEED, MAX_PAGE)
                if "feed_before" in result:
                    result["feed_changed"] = result["feed_observed_at_finish"]["sha256"] != result["feed_before"]["sha256"]
            except Exception as observation_error:
                result["feed_observation_error"] = type(observation_error).__name__
            result["finished_at_utc"] = now()
            receipt = run / "deployment.json"
            write_json(receipt, result)
            print(json.dumps({"status": result["status"], "receipt": str(receipt), "sha256": snapshot(receipt)["sha256"]}), flush=True)


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print("BLOCKED:", type(error).__name__ + ": " + str(error), file=sys.stderr)
        print("No automatic retry, policy change, service restart or release-asset deletion is attempted.", file=sys.stderr)
        raise SystemExit(1)
