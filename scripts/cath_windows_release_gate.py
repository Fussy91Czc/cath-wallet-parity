#!/usr/bin/env python3
"""Fail-closed local evidence gate shared by Windows release/page preparation.

This module reads evidence only. It never contacts GitHub, downloads a binary,
starts the wallet, publishes a release or changes a production page.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

REPOSITORY = "Fussy91Czc/cath-wallet-parity"
TAG = "cath-wallet-windows-v1.0.33-preview"
STABLE_TAG = "cath-wallet-v1.0.27"
PACKAGE = "CATH-Wallet-1.0.33-Windows-x64.zip"
PACKAGE_SIZE = 119607585
PACKAGE_SHA = "89bdcdcf3007f2abe8e25f21eec205c4d274429f6e5834ebf02c114f7739be40"
GUI_SHA = "a2835a3a39dce7b3608e5934807a29b8d99ea3bda13fa1b4d785e00811cf31dd"
SOURCE_COMMIT = "73125de579112b732b949075f512d4de8e80f4fe"
SOURCE_ARCHIVE_SHA = "8bd50a99e0951f749c678416cd71955c0d5c752e89c9cc9d044a98a5fba7f64f"
SOURCE_MANIFEST_SHA = "1c062b807bc502a95e6828a2625e763399ec376e433c226727616b717ad1fe47"
BASELINE_SHA = "bea6af574d124b32a1a2f2fc05716170587554d154c588bd8a262eb23ada166c"
HISTORICAL_CANDIDATE_SHA = "9d275eeec1a980d0c876152a2e355d3652e92be574b2360be9d70957bb52e6bb"
HISTORICAL_EVIDENCE_SHA = "e75e721015ed3d8d660f3b9f0f90aad10e01117cdd08657c1614e7df031e74cc"
LICENSE_SHA = "b83af3a1c567ec82f50432281812897e7c6f982d4a0188cc6fbecd3e1441eb2b"
SUMS_NAME = "CATH-Wallet-1.0.33-Windows-SHA256SUMS.txt"
LICENSE_NAME = "CATH-Wallet-LICENSE.txt"
MANIFEST_PATH = "wallet-releases/1.0.33/windows-preview-manifest.json"
QA_DIRECTORY = "wallet-releases/1.0.33/windows-normal-gui-qa"
QA_WORKFLOW = ".github/workflows/cath-windows-normal-133.yml"
SCREENSHOTS = ("01-old-receive.png", "02-old-update-offer.png", "03-new-receive.png")
PASSED_STAGES = {
    "hosted-desktop-preflight-and-defender-baseline-recorded",
    "exact-package-provenance",
    "old-offline-synthetic-wallet-created",
    "old-normal-gui-unlock-and-visible-address",
    "old-gui-updater-opened-browser-and-exact-download",
    "new-normal-gui-unlock-same-wallet-contact-and-visible-address",
}


class GateError(Exception):
    pass


def need(condition, message):
    if not condition:
        raise GateError(message)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def valid_sha(value):
    return isinstance(value, str) and re.fullmatch(r"[a-f0-9]{64}", value) is not None


def safe_path(root, relative):
    need(isinstance(relative, str), "Evidence path is missing")
    path = Path(relative)
    need(not path.is_absolute() and ".." not in path.parts, "Evidence path is not repository-relative")
    resolved = (root / path).resolve()
    need(resolved.is_relative_to(root.resolve()), "Evidence resolves outside the repository")
    return resolved


def read_bounded(root, relative, maximum=1024 * 1024):
    path = safe_path(root, relative)
    need(path.is_file() and path.stat().st_size <= maximum, "Required evidence file is missing or oversized")
    return path.read_bytes()


def bound_json(root, relative, expected_sha):
    need(valid_sha(expected_sha), "Evidence SHA-256 is pending or malformed")
    data = read_bounded(root, relative)
    need(sha256(data) == expected_sha, "Pinned evidence bytes changed")
    return json.loads(data)


def verify_local(root):
    root = Path(root).resolve()
    manifest = json.loads(read_bounded(root, MANIFEST_PATH))
    need(manifest["schema"] == "cath-windows-preview-v1", "Unexpected preview manifest schema")
    need(manifest["repository"] == REPOSITORY and manifest["tag"] == TAG, "Unexpected release target")
    need(manifest["prerelease"] is True and manifest["make_latest"] is False, "Preview/latest policy changed")
    need(manifest["latest_stable_must_remain"] == STABLE_TAG, "Stable release preservation policy changed")
    artifact = manifest["artifact"]
    need(artifact == {"name": PACKAGE, "bytes": PACKAGE_SIZE, "sha256": PACKAGE_SHA,
                     "gui_sha256": GUI_SHA, "checksums_name": SUMS_NAME,
                     "public_url": "https://lajkto.eu/cath/downloads/" + PACKAGE},
         "Rebuilt candidate identity changed")
    need(PACKAGE_SHA != HISTORICAL_CANDIDATE_SHA, "Historical and rebuilt candidates were conflated")

    # This first gate fails while the checked-in template still says pending.
    qa = manifest["runtime_qa"]
    need(qa["status"] == "passed" and type(qa["automation_exit_code"]) is int and qa["automation_exit_code"] == 0,
         "Actual normal GUI QA is pending or did not finish successfully")
    need(manifest["qualification"]["decision"] == "normal_gui_passed",
         "Normal GUI qualification has not been recorded")
    need(manifest["qualification"]["source_artifact_review"] == "passed",
         "Independent review of the rebuilt artifact is pending")
    need(isinstance(manifest["qualification"]["reviewer"], str)
         and bool(manifest["qualification"]["reviewer"].strip()), "Independent reviewer is missing")
    reviewed_screenshots = manifest["qualification"]["screenshots_reviewed"]
    need(set(reviewed_screenshots) == set(SCREENSHOTS)
         and all(value is True for value in reviewed_screenshots.values()),
         "All three real wallet windows require independent visual review")
    need(qa["old_version"] == "1.0.31" and qa["new_version"] == "1.0.33"
         and qa["old_zip_sha256"] == BASELINE_SHA, "Wrong old-wallet baseline")
    need(qa["evidence_path"] == QA_DIRECTORY + "/normal-gui-upgrade.json", "Unexpected GUI evidence path")
    need(qa["delivery_path"] == QA_DIRECTORY + "/private-delivery.json", "Unexpected delivery evidence path")
    result = bound_json(root, qa["evidence_path"], qa["evidence_sha256"])
    delivery = bound_json(root, qa["delivery_path"], qa["delivery_sha256"])
    need(result.get("status") == "pass" and result.get("phase") == "complete", "Partial/failed GUI evidence is insufficient")
    need("failure" not in result and "failure_type" not in result, "GUI evidence includes a failure")
    need("cleanup_failures" not in result, "GUI evidence records incomplete cleanup")
    https_fixture = result.get("https_fixture")
    need(isinstance(https_fixture, dict) and "cleanup_failures" not in https_fixture,
         "HTTPS fixture evidence is missing or records incomplete cleanup")
    need("default-trust-and-hostname-verified-https" in https_fixture.get("passed", []),
         "HTTPS fixture was not verified using normal certificate and hostname checks")
    need({"loopback-listener-close", "original-hosts-restore", "exact-ca-remove-and-verify-absent",
          "delete-qa-root.cer", "delete-qa-server.pem", "delete-qa-server-key.pem"}
         .issubset(set(https_fixture.get("cleanup_passed", []))), "HTTPS fixture cleanup proof is incomplete")
    need(PASSED_STAGES.issubset(set(result["passed"])), "Required normal GUI stages are absent")
    for key in ("same_key_sha256", "same_key_file_identity", "same_address", "same_contact",
                "normal_mode", "defender_unchanged", "internet_origin_marker_preserved",
                "normal_shell_startup", "child_environment_verified",
                "rpc_listener_owned_by_active_gui", "old_gui_rpc_closed_before_upgrade"):
        need(result.get(key) is True, "Required normal GUI safeguard did not pass")
    for key in ("layout_test_used", "public_production_feed_tested", "signed_or_relayed_transactions",
                "antivirus_clearance_claimed", "public_release"):
        need(result.get(key) is False, "GUI scope or safety boundary changed")
    need(result.get("native_gui_plugin") == "windows", "Offscreen/layout testing cannot qualify the release")
    need(result.get("browser_download_sha256") == PACKAGE_SHA, "GUI downloaded a different ZIP")
    need(result.get("source_endpoint") == "TLS fixture inside disposable VM", "Unexpected updater-test scope")
    before = result["defender_before"]
    need(set(before) == {"AntivirusEnabled", "RealTimeProtectionEnabled", "AMServiceEnabled"}
         and all(type(value) is bool for value in before.values())
         and result["defender_after"] == before, "Defender baseline/final evidence is incomplete or changed")

    run = qa["actions"]
    need(re.fullmatch(r"[1-9][0-9]{0,20}", str(run["run_id"])) is not None,
         "Actions run identity is pending")
    need(re.fullmatch(r"[1-9][0-9]{0,5}", str(run["attempt"])) is not None, "Actions attempt is pending")
    need(isinstance(run["head_sha"], str) and re.fullmatch(r"[a-f0-9]{40}", run["head_sha"]),
         "Actions source commit is pending")
    need(run["workflow_path"] == QA_WORKFLOW, "Unexpected QA workflow")
    need(type(run["results_artifact_id"]) is int and run["results_artifact_id"] > 0
         and valid_sha(run["results_artifact_sha256"]), "Actions result artifact identity is pending")
    need(delivery["package"] == PACKAGE and delivery["size"] == PACKAGE_SIZE
         and delivery["sha256"] == PACKAGE_SHA and delivery["source_reference"] == SOURCE_COMMIT,
         "Authenticated delivery does not describe the rebuilt candidate")
    need(delivery["run_id"] == str(run["run_id"]) and delivery["attempt"] == str(run["attempt"])
         and delivery["commit"] == run["head_sha"] and delivery["aes_gcm_authentication"] == "pass",
         "GUI evidence and authenticated receiving run do not match")

    screenshots = result["screenshots"]
    need(len(screenshots) == 3 and {item["file"] for item in screenshots} == set(SCREENSHOTS),
         "Exactly three named real-window screenshots are required")
    for item in screenshots:
        data = read_bounded(root, QA_DIRECTORY + "/" + item["file"], 16 * 1024 * 1024)
        need(valid_sha(item["sha256"]) and sha256(data) == item["sha256"], "Screenshot bytes changed")
        need(data.startswith(b"\x89PNG\r\n\x1a\n") and data[12:16] == b"IHDR" and len(data) >= 24,
             "Screenshot is not a PNG image")
        width, height = struct.unpack(">II", data[16:24])
        need(width == item["width"] and height == item["height"] and width >= 400 and height >= 300,
             "Screenshot dimensions differ from the actual GUI receipt")

    source = manifest["source"]
    need(source["commit"] == SOURCE_COMMIT and source["archive_sha256"] == SOURCE_ARCHIVE_SHA
         and source["manifest_sha256"] == SOURCE_MANIFEST_SHA, "Public source identity changed")
    build = bound_json(root, source["build_evidence_path"], source["build_evidence_sha256"])
    need(build["source_commit"] == SOURCE_COMMIT and build["source_archive_sha256"] == SOURCE_ARCHIVE_SHA
         and build["source_manifest_sha256"] == SOURCE_MANIFEST_SHA and build["source_files_verified"] == 615,
         "Build evidence refers to different source files")
    need(build["package"] == PACKAGE and build["package_bytes"] == PACKAGE_SIZE
         and build["package_sha256"] == PACKAGE_SHA and build["gui_sha256"] == GUI_SHA,
         "Build evidence refers to a different package")
    need(build["baseline_sha256"] == BASELINE_SHA and build["package_changed_paths"] == ["CATH-Wallet/cath-wallet.exe"]
         and build["runtime_and_licenses_byte_identical"] is True and build["native_build"]["native_rebuilt"] is False,
         "Public native runtime/license preservation is not established")
    need(build["prior_candidate_claims_inherited"] is False, "Historical candidate QA was incorrectly inherited")

    historical = manifest["historical_candidate"]
    need(historical["sha256"] == HISTORICAL_CANDIDATE_SHA and historical["claims_inherited"] is False,
         "Historical private candidate must remain separate")
    need(historical["evidence_path"] == "wallet-releases/1.0.33/Windows-upgrade-evidence.json"
         and historical["evidence_sha256"] == HISTORICAL_EVIDENCE_SHA, "Historical evidence binding changed")
    old_evidence = bound_json(root, historical["evidence_path"], HISTORICAL_EVIDENCE_SHA)
    need(old_evidence["new_zip_sha256"] == HISTORICAL_CANDIDATE_SHA, "Historical evidence was replaced")
    need(manifest["license"] == {"repository_path": "LICENSE", "asset_name": LICENSE_NAME, "sha256": LICENSE_SHA},
         "License binding changed")
    need(sha256(read_bounded(root, "LICENSE")) == LICENSE_SHA, "Repository license changed")
    need(manifest["distribution"] == {"mode": "windows_preview", "feed_changed_by_mirror_workflow": False,
         "feed_promotion": "separate_root_deployment_after_qa", "android_133_preserved": True,
         "debian13_hold_retained": True}, "Distribution boundary changed")
    notes = manifest["release_notes"]
    need(notes["path"] == "Windows-1.0.33-Release-Notes.md" and notes["status"] == "ready",
         "Release notes are still a draft")
    text = read_bounded(root, notes["path"]).decode("utf-8")
    need("PENDING" not in text and "DRAFT" not in text and PACKAGE_SHA in text and SOURCE_COMMIT in text,
         "Release notes contain unresolved placeholders or omit artifact/source identity")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    args = parser.parse_args()
    verify_local(args.repo_root)
    print(json.dumps({"local_evidence_gate": "satisfied", "artifact_sha256": PACKAGE_SHA,
                      "network_actions": False, "publication_performed": False}))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print("BLOCKED:", str(error) if isinstance(error, GateError) else type(error).__name__, file=sys.stderr)
        raise SystemExit(1)
