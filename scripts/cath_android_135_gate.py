#!/usr/bin/env python3
"""Verify exact Android 1.0.35 evidence before publication or page preparation.

Reads repository evidence only. Does not execute an APK, contact the network,
publish a release or change a production page.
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
VERSION = "1.0.35"
CODE = 135
TAG = "cath-wallet-android-v1.0.35-preview"
STABLE_TAG = "cath-wallet-v1.0.27"
PACKAGE = "CATH-Wallet-Android-arm64-1.0.35.apk"
ANDROID_PACKAGE = "eu.lajkto.cathwallet"
SUMS_NAME = "CATH-Wallet-Android-arm64-1.0.35-SHA256SUMS.txt"
CERTIFICATE_SHA = "d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb"
BASELINE_NAME = "CATH-Wallet-Android-arm64-1.0.34.apk"
BASELINE_SHA = "699250269893bf25606a45391c4c8bd2c100d323812d2f5bc9b511f3d9cc7f92"
BASELINE_SIZE = 47046833
LICENSE_NAME = "CATH-Wallet-LICENSE.txt"
LICENSE_SHA = "b83af3a1c567ec82f50432281812897e7c6f982d4a0188cc6fbecd3e1441eb2b"
DIRECTORY = "wallet-releases/1.0.35"
MANIFEST_PATH = DIRECTORY + "/android-preview-manifest.json"
SCREENSHOTS = ("old34-verified-update-ready.png", "system-update-confirmation.png",
               "system-update-result.png", "new35-unlocked-overview.png")
REQUIRED_TESTS = {"pq-dormant-ui-three-languages", "pq-migration-journal",
                  "public_migration_mock_qt", "public_migration_existing_journal",
                  "pq_status_badge_snapshot_qt", "pq-recovery-file-selection-and-privacy-lock",
                  "pq-migration-scan"}
REQUIRED_BUILD_STEPS = {"configure", "build", "package", "zipalign", "signature-verification"}
NATIVE_PAYLOAD_IDENTITIES = {'libcathd_mainnet.so': {'bytes': 16615920, 'sha256': '64207256ab4fdb49ca057ed4703e10d0d4818346cd1b40fe40991f058919d87d'}, 'libcathwallet_rpc.so': {'bytes': 15485864, 'sha256': 'd53db39964ab0f92a1ef6e4e3d4b619a866d1e8767d7f592abc9ad59539c3520'}, 'libcrypto_3.so': {'bytes': 4109088, 'sha256': 'f424590beeeff5860b4e8204fe476d3a38297c1017b7fcfc4954a93adbd22070'}, 'libssl_3.so': {'bytes': 662520, 'sha256': 'ffb3f4d22941b43a6bb9da63d3c39795645699c9d1f2cbf88f361e614be06ee1'}}
NATIVE_PAYLOADS = set(NATIVE_PAYLOAD_IDENTITIES)
REQUIRED_UPGRADE_CHECKS = {
    "initial_public_34", "actual_old_wallet_update_button", "actual_download_manager",
    "old_wallet_candidate_verifier", "system_install_source_permission", "actual_system_installer",
    "version_and_install_identity", "encrypted_wallet_preserved_before_open",
    "native_identity_contact_password", "actual_gui_unlock", "final_foreground",
    "guest_isolation_and_cleanup",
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


def valid_commit(value):
    return isinstance(value, str) and re.fullmatch(r"[a-f0-9]{40}", value) is not None


def read_bounded(root, relative, maximum=2 * 1024 * 1024):
    need(isinstance(relative, str), "Repository evidence path is missing")
    path = Path(relative)
    need(not path.is_absolute() and ".." not in path.parts, "Unexpected evidence path")
    resolved = (Path(root) / path).resolve()
    need(resolved.is_relative_to(Path(root).resolve()), "Evidence resolves outside the repository")
    need(resolved.is_file() and resolved.stat().st_size <= maximum,
         "Required evidence file is missing or oversized")
    return resolved.read_bytes()


def bound_json(root, reference, expected_path):
    need(reference["path"] == expected_path and valid_sha(reference["sha256"]),
         "Evidence identity is pending or malformed")
    data = read_bounded(root, expected_path)
    need(sha256(data) == reference["sha256"], "Pinned evidence bytes changed")
    return json.loads(data)


def verify_local(root):
    root = Path(root).resolve()
    manifest = json.loads(read_bounded(root, MANIFEST_PATH))
    need(manifest["schema"] == "cath-android-135-preview-v1", "Unexpected release manifest schema")
    need(manifest["repository"] == REPOSITORY and manifest["version"] == VERSION
         and manifest["tag"] == TAG, "Unexpected release identity")
    need(manifest["prerelease"] is True and manifest["make_latest"] is False
         and manifest["latest_stable_must_remain"] == STABLE_TAG, "Preview/latest policy changed")
    # Fail before any network action while the checked-in template is pending.
    qualification = manifest["qualification"]
    need(qualification["status"] == "passed" and qualification["build_review"] == "passed"
         and qualification["regression_review"] == "passed" and qualification["upgrade_review"] == "passed",
         "New build, regression and actual Android upgrade qualification are pending")
    need(isinstance(qualification["reviewer"], str) and qualification["reviewer"].strip(),
         "Independent release reviewer is missing")
    need(set(qualification["screenshots_reviewed"]) == set(SCREENSHOTS)
         and all(value is True for value in qualification["screenshots_reviewed"].values()),
         "All four original upgrade screenshots require independent visual review")
    artifact = manifest["artifact"]
    need(artifact["name"] == PACKAGE and artifact["public_url"] == "https://lajkto.eu/cath/downloads/" + PACKAGE
         and artifact["checksums_name"] == SUMS_NAME, "Unexpected APK/checksum target")
    need(type(artifact["bytes"]) is int and 1024 < artifact["bytes"] <= 256 * 1024 * 1024
         and valid_sha(artifact["sha256"]) and artifact["sha256"] != BASELINE_SHA,
         "New APK identity is pending or equals the old baseline")
    need(manifest["android"] == {"package": ANDROID_PACKAGE, "version_name": VERSION, "version_code": CODE,
                                "publisher_certificate_sha256": CERTIFICATE_SHA}, "Android version/publisher identity changed")
    source = manifest["source"]
    need(valid_commit(source["commit"]) and valid_sha(source["manifest_sha256"])
         and source["files"] == 621, "Exact source identity is pending")
    build = bound_json(root, manifest["evidence"]["build"], DIRECTORY + "/android-build.json")
    need(build["schema"] == "cath-android-build-v1", "Unexpected build receipt schema")
    need(build["source"]["commit"] == source["commit"] and build["source"]["files"] == source["files"]
         and build["source"]["manifest_sha256"] == source["manifest_sha256"]
         and build["source"]["unchanged_during_build"] is True, "Build source differs from the reviewed source")
    candidate = build["artifact"]
    need(candidate["name"] == PACKAGE and candidate["bytes"] == artifact["bytes"]
         and candidate["sha256"] == artifact["sha256"] and candidate["package"] == ANDROID_PACKAGE
         and candidate["version_name"] == VERSION and candidate["version_code"] == CODE
         and candidate["certificate_sha256"] == CERTIFICATE_SHA, "Build/signature receipt describes another APK")
    stages = build["stages"]
    need(isinstance(stages, list) and len({item["step"] for item in stages}) == len(stages)
         and REQUIRED_BUILD_STEPS.issubset({item["step"] for item in stages}),
         "Required build/signature stages are missing or duplicated")
    need(all(type(item["exit_code"]) is int and item["exit_code"] == 0
             and valid_sha(item["log_sha256"]) for item in stages), "A new build/signature stage failed")
    signatures = build["signatures"]
    need(signatures["v2"] is True and signatures["v3"] is True
         and signatures["same_publisher_as_public_134"] is True, "Original publisher signature is not verified")
    native = build["native_payload_preserved"]
    need(isinstance(native, dict) and set(native) == NATIVE_PAYLOADS
         and all(item["unchanged"] is True and item["sha256"] == NATIVE_PAYLOAD_IDENTITIES[name]["sha256"]
                 and item["bytes"] == NATIVE_PAYLOAD_IDENTITIES[name]["bytes"] for name, item in native.items()),
         "The four original native payloads are not preserved")
    need(build["published"] is False, "Build receipt must describe the original unpublished candidate")
    tests = bound_json(root, manifest["evidence"]["regression"], DIRECTORY + "/regression-tests.json")
    need(tests["schema"] == "cath-android-regression-v1" and tests["source_commit"] == source["commit"],
         "Regression receipt refers to another source")
    rows = tests["tests"]
    need(isinstance(rows, list) and len({item["name"] for item in rows}) == len(rows)
         and REQUIRED_TESTS.issubset({item["name"] for item in rows}), "Required regression suites are absent or duplicated")
    need(all(type(item["exit_code"]) is int and item["exit_code"] == 0
             and valid_sha(item["log_sha256"]) for item in rows), "A new regression suite did not pass")
    upgrade = bound_json(root, manifest["evidence"]["upgrade"], DIRECTORY + "/android-direct-update-qa.json")
    need(upgrade["schema_version"] == 2 and upgrade["result"] == "PASS_OPERATOR_ASSISTED_CONTROLLED_QA",
         "Actual .34 to .35 in-app upgrade did not pass")
    need(type(upgrade["execution"]["controller_exit"]) is int and upgrade["execution"]["controller_exit"] == 0,
         "New upgrade controller did not finish successfully")
    old = upgrade["artifacts"]["old"]
    need(old["filename"] == BASELINE_NAME and old["bytes"] == BASELINE_SIZE and old["sha256"] == BASELINE_SHA
         and old["package"] == ANDROID_PACKAGE and old["version_name"] == "1.0.34" and old["version_code"] == 134,
         "Upgrade did not start from the exact published .34")
    new = upgrade["artifacts"]["new"]
    need(new["filename"] == PACKAGE and new["bytes"] == artifact["bytes"] and new["sha256"] == artifact["sha256"]
         and new["package"] == ANDROID_PACKAGE and new["version_name"] == VERSION and new["version_code"] == CODE,
         "Upgrade did not install the exact new signed APK")
    need(upgrade["artifacts"]["publisher_certificate_sha256"] == CERTIFICATE_SHA
         and upgrade["artifacts"]["same_original_publisher_certificate"] is True
         and upgrade["artifacts"]["downloaded_cached_and_installed_apk_hashes_equal_new_sha256"] is True,
         "Downloaded/installed bytes or publisher identity differ")
    checks = upgrade["checks"]
    need(isinstance(checks, list) and len({item["id"] for item in checks}) == len(checks)
         and REQUIRED_UPGRADE_CHECKS.issubset({item["id"] for item in checks}),
         "Required in-app/system-installer/data-preservation checks are absent or duplicated")
    need(all(item["status"] in ("pass", "visual_pass") for item in checks), "A new upgrade check did not pass")
    scope = upgrade["scope"]
    need(scope["synthetic_zero_funds_wallet_only"] is True and scope["apk_modified_or_test_resigned"] is False
         and scope["physical_device_test"] is False and scope["production_feed_changed_by_test"] is False,
         "Upgrade evidence exceeds the controlled synthetic-wallet scope")
    visual = upgrade["visual_review"]["parent_independent_review"]
    need(visual["status"] == "confirmed" and visual["reviewer"] == qualification["reviewer"],
         "Independent visual review is missing or inconsistent")
    for name in SCREENSHOTS:
        item = upgrade["images"][name]
        data = read_bounded(root, DIRECTORY + "/android-direct-update/" + name, 16 * 1024 * 1024)
        need(valid_sha(item["sha256"]) and sha256(data) == item["sha256"] and len(data) == item["bytes"],
             "Original upgrade screenshot bytes changed")
        need(data.startswith(b"\x89PNG\r\n\x1a\n") and len(data) >= 24 and data[12:16] == b"IHDR",
             "Upgrade screenshot is not a PNG")
        width, height = struct.unpack(">II", data[16:24])
        need(width == item["width"] and height == item["height"] and width >= 200 and height >= 300,
             "Upgrade screenshot dimensions changed")
    need(manifest["license"] == {"path": "LICENSE", "asset_name": LICENSE_NAME, "sha256": LICENSE_SHA}
         and sha256(read_bounded(root, "LICENSE")) == LICENSE_SHA, "License identity changed")
    need(manifest["distribution"] == {"mode": "android_preview", "feed_changed_by_mirror_workflow": False,
         "feed_promotion": "separate_root_deployment_after_qa", "windows_channel": "1.0.31",
         "linux_channels": "1.0.34", "debian13_hold_retained": True}, "Distribution scope changed")
    notes = manifest["release_notes"]
    need(notes["path"] == "Android-1.0.35-Release-Notes.md" and notes["status"] == "ready",
         "Release notes are still a draft")
    note_text = read_bounded(root, notes["path"]).decode("utf-8")
    need("PENDING" not in note_text and "DRAFT" not in note_text
         and artifact["sha256"] in note_text and source["commit"] in note_text,
         "Release notes contain placeholders or omit exact artifact/source identity")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    args = parser.parse_args()
    manifest = verify_local(args.repo_root)
    print(json.dumps({"local_evidence_gate": "satisfied", "artifact_sha256": manifest["artifact"]["sha256"],
                      "network_actions": False, "publication_performed": False}))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print("BLOCKED:", str(error) if isinstance(error, GateError) else type(error).__name__, file=sys.stderr)
        raise SystemExit(1)
