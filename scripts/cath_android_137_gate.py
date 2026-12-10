#!/usr/bin/env python3
"""Verify the pinned Android 1.0.37 build, migration and upgrade evidence.

Reads retained evidence only; never executes an APK or sends a transaction.
The focused adb upgrade does not claim another in-app HTTP download test.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys

from cath_android_135_gate import GateError, need, read_bounded, sha256, valid_sha, bound_json

REPOSITORY = "Fussy91Czc/cath-wallet-parity"
VERSION = "1.0.37"
CODE = 137
TAG = "cath-wallet-android-v1.0.37-preview"
STABLE_TAG = "cath-wallet-v1.0.27"
PACKAGE = "CATH-Wallet-Android-arm64-1.0.37.apk"
ANDROID_PACKAGE = "eu.lajkto.cathwallet"
SUMS_NAME = "CATH-Wallet-Android-arm64-1.0.37-SHA256SUMS.txt"
CERTIFICATE_SHA = "d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb"
APK_SHA = "0cc5a71feda702aa5aec912577176de51092ad9ce39dd95b97f5a2a5b607301d"
APK_SIZE = 47112369
SOURCE_COMMIT = "15ebd0f2cc4e15848db4ed60a166a5db1e70b67c"
SOURCE_MANIFEST = "fc069716c8548e2d91a817d6e99523517c09a3cb4129b78a9175fd832b18aae6"
BASELINE_SHA = "f100a44429d6e842e53f97f6b197a622130898f31d1cf49ee698c571f49f1522"
LICENSE_NAME = "CATH-Wallet-LICENSE.txt"
LICENSE_SHA = "b83af3a1c567ec82f50432281812897e7c6f982d4a0188cc6fbecd3e1441eb2b"
DIRECTORY = "wallet-releases/1.0.37"
MANIFEST_PATH = DIRECTORY + "/android-preview-manifest.json"
BUILD_STEPS = {"configure", "build", "prepare-apk", "package", "baseline-signature-verification",
               "package-metadata", "zipalign", "sign", "signature-verification",
               "zipalign-verification", "signed-package-metadata"}
UPGRADE_CHECKS = {"old36_installed", "new37_installed", "install_identity_preserved",
                  "encrypted_wallet_preserved_before_open", "original_password_address_contact",
                  "actual_gui_unlock", "guest_cleanup"}
NATIVE = {
    "libcathd_mainnet.so": {"sha256": "64207256ab4fdb49ca057ed4703e10d0d4818346cd1b40fe40991f058919d87d", "bytes": 16615920, "unchanged": True},
    "libcathwallet_rpc.so": {"sha256": "27eef47d28e799ab0f6c206a7918b2b9655b89a230e48e283cc4dbb514255b28", "bytes": 15500584, "unchanged": False},
    "libcrypto_3.so": {"sha256": "f424590beeeff5860b4e8204fe476d3a38297c1017b7fcfc4954a93adbd22070", "bytes": 4109088, "unchanged": True},
    "libssl_3.so": {"sha256": "ffb3f4d22941b43a6bb9da63d3c39795645699c9d1f2cbf88f361e614be06ee1", "bytes": 662520, "unchanged": True},
}
PINNED_EVIDENCE = {
    "build": ("android-build.json", "c0bb299c9356b1724f97b8fbbbc9966e0bcac72101d56c641b6abaf448be5985"),
    "regression": ("regression-tests.json", "af863c5193f99d37fbf469e129a732385e1ee76dc66fba70bd987f3c91359c7e"),
    "upgrade": ("release-install-gate.json", "4aba886406da51696e0b0d3be0396fec3f35e269d4d3b310f7039ffa93239622"),
    "funded": ("funded-e2e-result.json", "998bdb41a62e47c033dd249e5a5f9c168da588c81ff2d9aa01abaf3159814486"),
    "feed": ("shipping-feed-verification.json", "3a1fccd1fc2b9dfe291acd4697c569493605bfe16c1ca9c93ccce1be11c9696b"),
}


def bound_evidence(root, manifest, key):
    filename, digest = PINNED_EVIDENCE[key]
    expected = {"path": DIRECTORY + "/" + filename, "sha256": digest}
    need(manifest["evidence"][key] == expected, "Reviewed evidence identity changed")
    return bound_json(root, expected, expected["path"])


def artifact_matches(value, version, code, digest, size):
    return (value.get("version_name") == version and value.get("version_code") == code
            and value.get("package") == ANDROID_PACKAGE and value.get("sha256") == digest
            and value.get("bytes") == size)


def checked_log(root, filename, digest):
    need(Path(filename).name == filename and valid_sha(digest), "Unexpected log identity")
    need(sha256(read_bounded(root, DIRECTORY + "/qa/logs/" + filename)) == digest,
         "Retained execution log changed")


def verify_local(root):
    root = Path(root).resolve()
    manifest = json.loads(read_bounded(root, MANIFEST_PATH))
    need(manifest["schema"] == "cath-android-137-preview-v1"
         and manifest["repository"] == REPOSITORY and manifest["version"] == VERSION
         and manifest["tag"] == TAG, "Unexpected release identity")
    need(manifest["prerelease"] is True and manifest["make_latest"] is False
         and manifest["latest_stable_must_remain"] == STABLE_TAG, "Preview/latest policy changed")
    artifact = manifest["artifact"]
    need(artifact == {"name": PACKAGE, "bytes": APK_SIZE, "sha256": APK_SHA,
                     "checksums_name": SUMS_NAME, "public_url": "https://lajkto.eu/cath/downloads/" + PACKAGE},
         "Pinned APK identity changed")
    need(manifest["android"] == {"package": ANDROID_PACKAGE, "version_name": VERSION,
         "version_code": CODE, "publisher_certificate_sha256": CERTIFICATE_SHA}, "Android identity changed")
    need(manifest["source"] == {"commit": SOURCE_COMMIT, "files": 622,
         "manifest_sha256": SOURCE_MANIFEST}, "Exact source identity changed")
    q = manifest["qualification"]
    need(all(q[key] == "passed" for key in ("status", "build_review", "regression_review", "upgrade_review", "funded_review"))
         and q["physical_device_test"] is False and q["updater_http_flow_retested"] is False,
         "Qualification is incomplete or exceeds the measured scope")
    build = bound_evidence(root, manifest, "build")
    need(build["schema"] == "cath-android-build-v1" and build["status"] == "signed-and-verified"
         and build["source"]["commit"] == SOURCE_COMMIT and build["source"]["files"] == 622
         and build["source"]["manifest_sha256"] == SOURCE_MANIFEST
         and build["source"]["unchanged_during_build"] is True
         and build["source"]["unchanged_after_signing"] is True, "Build source differs")
    need(artifact_matches(build["artifact"], VERSION, CODE, APK_SHA, APK_SIZE)
         and build["artifact"]["certificate_sha256"] == CERTIFICATE_SHA, "Signed artifact differs")
    stages = build["stages"]
    need(len(stages) == len(BUILD_STEPS) and {x["step"] for x in stages} == BUILD_STEPS,
         "Required build stages missing or duplicated")
    for row in stages:
        need(type(row["exit_code"]) is int and row["exit_code"] == 0, "A required build stage failed")
        checked_log(root, row["log_file"], row["log_sha256"])
    need(build["signatures"]["v2"] is True and build["signatures"]["v3"] is True
         and build["signatures"]["same_publisher_as_public_136"] is True
         and build["signatures"]["certificate_sha256"] == CERTIFICATE_SHA, "Publisher signature differs")
    need(build["native_payload_preserved"] == NATIVE, "Native payload differs from the qualified new wallet RPC")
    need(build["published"] is False and build["apk_payload_unchanged_by_signing"]["all_equal"] is True,
         "Expected the original immutable prepublication build receipt")
    tests = bound_evidence(root, manifest, "regression")
    need(tests["schema"] == "cath-android-137-regression-v1" and tests["source_commit"] == SOURCE_COMMIT
         and tests["status"] == "passed", "Regression source or result differs")
    rows = {x["name"]: x for x in tests["tests"]}
    expected = {"migration-controller", "migration-journal", "qml-three-languages",
                "real-funded-two-node-migration", "linked-native-linux", "linked-native-android", "linked-native-early"}
    need(len(rows) == len(tests["tests"]) and set(rows) == expected, "Required regressions are missing")
    need(all(type(x["exit_code"]) is int and x["exit_code"] == 0 for x in rows.values()), "A regression failed")
    for name in ("migration-controller", "migration-journal", "qml-three-languages"):
        checked_log(root, "release-137-" + name + ".log", rows[name]["log_sha256"])
    for kind in ("linux", "android", "early"):
        row = rows["linked-native-" + kind]
        native = bound_json(root, {"path": DIRECTORY + "/native/linked-" + kind + "-receipt.json",
                                  "sha256": row["receipt_sha256"]},
                            DIRECTORY + "/native/linked-" + kind + "-receipt.json")
        need(native["exit"] == 0 and native["kind"] == kind
             and native["artifact_sha256"] == row["artifact_sha256"], "Native linked result differs")
    funded = bound_evidence(root, manifest, "funded")
    need(funded["isolated"] is True and funded["genesis"] == "372616f8f4c622d4ffce0df54429f53422d3821fef10b48fb1edf67f356c58ca"
         and funded["passed"] == len(funded["checks"]) == 33 and len(funded["transactions"]) == 2
         and funded["total_input_count"] == 20 and funded["source_atoms"] == 400000000000
         and funded["principal_atoms"] == 399989880320 and funded["fee_atoms"] == 10119680
         and funded["unallocated_atoms"] == 0 and funded["wallet_sha256"] == rows["linked-native-early"]["artifact_sha256"],
         "Funded isolated migration proof differs")
    need(rows["real-funded-two-node-migration"]["receipt_sha256"] == PINNED_EVIDENCE["funded"][1],
         "Funded regression is not bound to retained evidence")
    upgrade = bound_evidence(root, manifest, "upgrade")
    need(upgrade["result"] == "passed" and upgrade["source_commit"] == SOURCE_COMMIT
         and type(upgrade["controller_exit"]) is int and upgrade["controller_exit"] == 0,
         "Actual signed Android upgrade is incomplete")
    need(artifact_matches(upgrade["new_artifact"], VERSION, CODE, APK_SHA, APK_SIZE)
         and upgrade["new_artifact"]["certificate_sha256"] == CERTIFICATE_SHA
         and artifact_matches(upgrade["old_artifact"], "1.0.36", 136, BASELINE_SHA, 47075505),
         "Upgrade did not use the exact public baseline and new signed APK")
    checks = upgrade["checks"]
    need(len(checks) == len(UPGRADE_CHECKS) and {x["id"] for x in checks} == UPGRADE_CHECKS
         and all(x["status"] == "pass" for x in checks), "Upgrade preservation checks failed")
    need(upgrade["scope"] == {"empty_wallet": True, "physical_device": False, "user_wallet_access": False,
         "updater_http_flow_retested": False, "guest_network_egress_blocked": True}, "Upgrade scope differs")
    publication = bound_json(root, manifest["evidence"]["publication"], DIRECTORY + "/publication-receipt.json")
    need(publication["published"] is True and publication["version"] == VERSION
         and publication["source_commit"] == SOURCE_COMMIT and publication["apk_sha256"] == APK_SHA
         and publication["size"] == APK_SIZE and publication["install_checks"] == 7
         and publication["funded_checks"] == 33 and publication["live_sha256_verified"] is True,
         "Official publication proof differs")
    need(set(publication["feed"]) == {"cs", "en", "de"} and all(x == {"latest": VERSION,
         "path": "/cath/downloads/" + PACKAGE} for x in publication["feed"].values()), "Published Android channel differs")
    feed = bound_evidence(root, manifest, "feed")
    expected_channels = {
        "Android": {"path": "/cath/downloads/" + PACKAGE, "version": VERSION},
        "AppImage": {"path": "/cath/downloads/CATH-Wallet-1.0.34-Linux-x86_64.AppImage", "version": "1.0.34"},
        "Debian11": {"path": "/cath/downloads/CATH-Wallet-1.0.34-Linux-Legacy-Debian11-x86_64.tar.gz", "version": "1.0.34"},
        "Ubuntu22": {"path": "/cath/downloads/CATH-Wallet-1.0.34-Ubuntu22.04-amd64.deb", "version": "1.0.34"},
        "Windows": {"path": "/cath/downloads/CATH-Wallet-1.0.31-Windows-x64.zip", "version": "1.0.31"},
        "Debian13": {"path": "", "version": None}, "Unsupported": {"path": "", "version": None},
    }
    need(feed["passed"] is True and feed["same_shipping_parser"] is True
         and feed["source_commit"] == SOURCE_COMMIT and set(feed["channels"]) == {"cs", "en", "de"}
         and all(row["http_status"] == 200 and row["exit"] == 0 and row["result"] == expected_channels
                 for row in feed["channels"].values()), "Actual shipping selector proof differs")
    need(manifest["license"] == {"path": "LICENSE", "asset_name": LICENSE_NAME, "sha256": LICENSE_SHA}
         and sha256(read_bounded(root, "LICENSE")) == LICENSE_SHA, "License changed")
    need(manifest["distribution"] == {"mode": "android_preview", "feed_changed_by_mirror_workflow": False,
         "windows_channel": "1.0.31", "linux_channels": "1.0.34", "debian13_hold_retained": True},
         "Distribution scope changed")
    notes = manifest["release_notes"]
    need(notes == {"path": "Android-1.0.37-Release-Notes.md", "status": "ready"}, "Notes are not ready")
    body = read_bounded(root, notes["path"]).decode("utf-8")
    need("PENDING" not in body and "DRAFT" not in body and APK_SHA in body and SOURCE_COMMIT in body,
         "Notes contain placeholders or omit final identities")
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
