#!/usr/bin/env python3
"""Verify the exact Android 1.0.36 UX build and focused upgrade evidence.

This release changes GUI/controller presentation. It reuses the already qualified
updater and native payloads. Its new Android qualification is an install -r smoke
test, explicitly not a repeat of the 1.0.34-to-1.0.35 in-app download flow.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys

from cath_android_135_gate import (
    GateError, need, read_bounded, sha256, valid_sha, valid_commit, bound_json,
    NATIVE_PAYLOAD_IDENTITIES, REQUIRED_BUILD_STEPS, REQUIRED_TESTS,
)

REPOSITORY = "Fussy91Czc/cath-wallet-parity"
VERSION = "1.0.36"
CODE = 136
TAG = "cath-wallet-android-v1.0.36-preview"
STABLE_TAG = "cath-wallet-v1.0.27"
PACKAGE = "CATH-Wallet-Android-arm64-1.0.36.apk"
ANDROID_PACKAGE = "eu.lajkto.cathwallet"
SUMS_NAME = "CATH-Wallet-Android-arm64-1.0.36-SHA256SUMS.txt"
CERTIFICATE_SHA = "d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb"
BASELINE_NAME = "CATH-Wallet-Android-arm64-1.0.35.apk"
BASELINE_SHA = "0ab0b45e18bf3f1f00691d79b20c745f6589e0a0cc192c64522337836cf96d07"
BASELINE_SIZE = 47059121
LICENSE_NAME = "CATH-Wallet-LICENSE.txt"
LICENSE_SHA = "b83af3a1c567ec82f50432281812897e7c6f982d4a0188cc6fbecd3e1441eb2b"
DIRECTORY = "wallet-releases/1.0.36"
MANIFEST_PATH = DIRECTORY + "/android-preview-manifest.json"
REQUIRED_UPGRADE_CHECKS = {
    "old35_installed", "new36_installed", "install_identity_preserved",
    "encrypted_wallet_preserved_before_open", "original_password_address_contact",
    "actual_gui_unlock", "guest_cleanup",
}


def artifact_matches(value, filename, version, code, digest, size):
    return (value.get("filename", value.get("name")) == filename
            and value.get("version_name") == version and value.get("version_code") == code
            and value.get("package") == ANDROID_PACKAGE
            and value.get("sha256") == digest and value.get("bytes") == size)


def checked_logs(root, rows):
    for row in rows:
        need(type(row["exit_code"]) is int and row["exit_code"] == 0
             and valid_sha(row["log_sha256"]), "A required execution stage failed")
        name = row["log_file"]
        need(Path(name).name == name, "Unexpected log path")
        data = read_bounded(root, DIRECTORY + "/qa/logs/" + name, 16 * 1024 * 1024)
        need(sha256(data) == row["log_sha256"], "Retained execution log changed")


def verify_local(root):
    root = Path(root).resolve()
    manifest = json.loads(read_bounded(root, MANIFEST_PATH))
    need(manifest["schema"] == "cath-android-136-preview-v1"
         and manifest["repository"] == REPOSITORY and manifest["version"] == VERSION
         and manifest["tag"] == TAG, "Unexpected release identity")
    need(manifest["prerelease"] is True and manifest["make_latest"] is False
         and manifest["latest_stable_must_remain"] == STABLE_TAG, "Preview/latest policy changed")
    q = manifest["qualification"]
    need(all(q[key] == "passed" for key in ("status", "build_review", "regression_review", "upgrade_review"))
         and isinstance(q["reviewer"], str) and q["reviewer"].strip(), "Qualification is incomplete")
    artifact = manifest["artifact"]
    need(artifact["name"] == PACKAGE and artifact["public_url"] == "https://lajkto.eu/cath/downloads/" + PACKAGE
         and artifact["checksums_name"] == SUMS_NAME and valid_sha(artifact["sha256"])
         and artifact["sha256"] != BASELINE_SHA and type(artifact["bytes"]) is int
         and 1024 < artifact["bytes"] <= 256 * 1024 * 1024, "APK identity is invalid")
    need(manifest["android"] == {"package": ANDROID_PACKAGE, "version_name": VERSION,
         "version_code": CODE, "publisher_certificate_sha256": CERTIFICATE_SHA}, "Android identity changed")
    source = manifest["source"]
    need(valid_commit(source["commit"]) and valid_sha(source["manifest_sha256"])
         and source["files"] == 621, "Exact source identity is missing")
    build = bound_json(root, manifest["evidence"]["build"], DIRECTORY + "/android-build.json")
    need(build["schema"] == "cath-android-build-v1" and build["source"]["commit"] == source["commit"]
         and build["source"]["files"] == source["files"]
         and build["source"]["manifest_sha256"] == source["manifest_sha256"]
         and build["source"]["unchanged_during_build"] is True, "Build source differs")
    need(artifact_matches(build["artifact"], PACKAGE, VERSION, CODE, artifact["sha256"], artifact["bytes"])
         and build["artifact"]["certificate_sha256"] == CERTIFICATE_SHA, "Signed artifact differs")
    stages = build["stages"]
    need(len({x["step"] for x in stages}) == len(stages)
         and REQUIRED_BUILD_STEPS.issubset({x["step"] for x in stages}), "Required build stages missing")
    checked_logs(root, stages)
    need(build["signatures"]["v2"] is True and build["signatures"]["v3"] is True
         and build["signatures"]["certificate_sha256"] == CERTIFICATE_SHA,
         "Original signing identity is not verified")
    native = build["native_payload_preserved"]
    need(set(native) == set(NATIVE_PAYLOAD_IDENTITIES)
         and all(value["unchanged"] is True and value["sha256"] == NATIVE_PAYLOAD_IDENTITIES[name]["sha256"]
                 and value["bytes"] == NATIVE_PAYLOAD_IDENTITIES[name]["bytes"] for name, value in native.items()),
         "Original native payloads changed")
    need(build["published"] is False, "Expected the original unpublished build receipt")
    tests = bound_json(root, manifest["evidence"]["regression"], DIRECTORY + "/regression-tests.json")
    need(tests["schema"] == "cath-android-regression-v1" and tests["source_commit"] == source["commit"]
         and tests["status"] == "passed", "Regression source or result differs")
    rows = tests["tests"]
    need(len({x["name"] for x in rows}) == len(rows)
         and REQUIRED_TESTS.issubset({x["name"] for x in rows}), "Required regressions are missing")
    checked_logs(root, rows)
    upgrade = bound_json(root, manifest["evidence"]["upgrade"], DIRECTORY + "/android-install-smoke.json")
    need(upgrade["schema"] == "cath-android-install-smoke-v1" and upgrade["result"] == "passed"
         and upgrade["method"] == "adb-install-r" and upgrade["source_commit"] == source["commit"],
         "Actual .35-to-.36 install smoke is missing")
    need(artifact_matches(upgrade["artifacts"]["old"], BASELINE_NAME, "1.0.35", 135, BASELINE_SHA, BASELINE_SIZE),
         "Install smoke did not start from the published .35")
    need(artifact_matches(upgrade["artifacts"]["new"], PACKAGE, VERSION, CODE, artifact["sha256"], artifact["bytes"]),
         "Install smoke did not use this signed .36")
    need(upgrade["artifacts"]["publisher_certificate_sha256"] == CERTIFICATE_SHA
         and upgrade["artifacts"]["same_original_publisher_certificate"] is True, "Upgrade publisher changed")
    checks = upgrade["checks"]
    need(len({x["id"] for x in checks}) == len(checks)
         and REQUIRED_UPGRADE_CHECKS.issubset({x["id"] for x in checks})
         and all(x["status"] in ("pass", "visual_pass") for x in checks), "Upgrade preservation checks failed")
    scope = upgrade["scope"]
    need(scope["synthetic_zero_funds_wallet_only"] is True
         and scope["apk_modified_or_test_resigned"] is False
         and scope["physical_device_test"] is False and scope["user_wallet_access"] is False,
         "Install evidence exceeds disposable-wallet scope")
    images = upgrade["images"]
    need(isinstance(images, dict) and len(images) >= 2
         and set(q["screenshots_reviewed"]) == set(images)
         and all(x is True for x in q["screenshots_reviewed"].values()), "Independent image review is incomplete")
    for name, item in images.items():
        need(Path(name).name == name, "Unexpected screenshot path")
        data = read_bounded(root, DIRECTORY + "/android-install-smoke/" + name, 16 * 1024 * 1024)
        need(sha256(data) == item["sha256"] and len(data) == item["bytes"]
             and data.startswith(b"\x89PNG\r\n\x1a\n"), "Original screenshot bytes changed")
    need(manifest["license"] == {"path": "LICENSE", "asset_name": LICENSE_NAME, "sha256": LICENSE_SHA}
         and sha256(read_bounded(root, "LICENSE")) == LICENSE_SHA, "License changed")
    need(manifest["distribution"] == {"mode": "android_preview", "feed_changed_by_mirror_workflow": False,
         "feed_promotion": "separate_root_deployment_after_qa", "windows_channel": "1.0.31",
         "linux_channels": "1.0.34", "debian13_hold_retained": True}, "Distribution scope changed")
    notes = manifest["release_notes"]
    need(notes["path"] == "Android-1.0.36-Release-Notes.md" and notes["status"] == "ready", "Notes are not ready")
    body = read_bounded(root, notes["path"]).decode("utf-8")
    need("PENDING" not in body and "DRAFT" not in body
         and artifact["sha256"] in body and source["commit"] in body, "Notes omit final identities")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    manifest = verify_local(parser.parse_args().repo_root)
    print(json.dumps({"local_evidence_gate": "satisfied", "artifact_sha256": manifest["artifact"]["sha256"],
                      "network_actions": False, "publication_performed": False}))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print("BLOCKED:", str(error) if isinstance(error, GateError) else type(error).__name__, file=sys.stderr)
        raise SystemExit(1)
