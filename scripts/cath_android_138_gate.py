#!/usr/bin/env python3
"""Verify the reviewed Android 1.0.38 build and release evidence without running it.

The final reviewed manifest digest is inserted only after actual build, upgrade,
rendering and public-distribution evidence is available. Unfinished evidence
fails closed. Earlier native migration results remain explicitly inherited.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys

from cath_android_135_gate import GateError, need, read_bounded, sha256, valid_sha, bound_json

REPOSITORY = "Fussy91Czc/cath-wallet-parity"
VERSION = "1.0.38"
CODE = 138
TAG = "cath-wallet-android-v1.0.38-preview"
STABLE_TAG = "cath-wallet-v1.0.27"
PACKAGE = "CATH-Wallet-Android-arm64-1.0.38.apk"
ANDROID_PACKAGE = "eu.lajkto.cathwallet"
SUMS_NAME = "CATH-Wallet-Android-arm64-1.0.38-SHA256SUMS.txt"
CERTIFICATE_SHA = "d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb"
BASELINE_SHA = "0cc5a71feda702aa5aec912577176de51092ad9ce39dd95b97f5a2a5b607301d"
BASELINE_SIZE = 47112369
LICENSE_NAME = "CATH-Wallet-LICENSE.txt"
LICENSE_SHA = "b83af3a1c567ec82f50432281812897e7c6f982d4a0188cc6fbecd3e1441eb2b"
DIRECTORY = "wallet-releases/1.0.38"
MANIFEST_PATH = DIRECTORY + "/android-preview-manifest.json"
# A hash of a finalized, independently inspected manifest replaces this marker.
REVIEWED_MANIFEST_SHA = "f025be2fb64505e7f70209f0297ab8a04cf51c29b6bd040021c8e0bc575c7a48"
BUILD_STEPS = {"configure", "build", "prepare-apk", "package", "baseline-signature-verification",
               "package-metadata", "zipalign", "sign", "signature-verification",
               "zipalign-verification", "signed-package-metadata"}
UPGRADE_CHECKS = {"old37_installed", "new38_installed", "install_identity_preserved",
                  "encrypted_wallet_preserved_before_open", "original_password_address_contact",
                  "actual_gui_unlock", "guest_cleanup"}
NATIVE = {
    "libcathd_mainnet.so": {"sha256": "64207256ab4fdb49ca057ed4703e10d0d4818346cd1b40fe40991f058919d87d", "bytes": 16615920},
    "libcathwallet_rpc.so": {"sha256": "27eef47d28e799ab0f6c206a7918b2b9655b89a230e48e283cc4dbb514255b28", "bytes": 15500584},
    "libcrypto_3.so": {"sha256": "f424590beeeff5860b4e8204fe476d3a38297c1017b7fcfc4954a93adbd22070", "bytes": 4109088},
    "libssl_3.so": {"sha256": "ffb3f4d22941b43a6bb9da63d3c39795645699c9d1f2cbf88f361e614be06ee1", "bytes": 662520},
}


def artifact_matches(value, version, code, digest, size):
    return (value.get("version_name") == version and value.get("version_code") == code
            and value.get("package") == ANDROID_PACKAGE and value.get("sha256") == digest
            and value.get("bytes") == size)


def verify_local(root):
    root = Path(root).resolve()
    need(valid_sha(REVIEWED_MANIFEST_SHA), "Final review and immutable manifest pin are incomplete")
    raw = read_bounded(root, MANIFEST_PATH)
    need(sha256(raw) == REVIEWED_MANIFEST_SHA, "Reviewed manifest identity changed")
    manifest = json.loads(raw)
    need(manifest["schema"] == "cath-android-138-preview-v1"
         and manifest["repository"] == REPOSITORY and manifest["version"] == VERSION
         and manifest["tag"] == TAG, "Unexpected release identity")
    need(manifest["prerelease"] is True and manifest["make_latest"] is False
         and manifest["latest_stable_must_remain"] == STABLE_TAG, "Preview/latest policy changed")
    artifact = manifest["artifact"]
    need(artifact["name"] == PACKAGE and type(artifact["bytes"]) is int and artifact["bytes"] > 0
         and valid_sha(artifact["sha256"]) and artifact["checksums_name"] == SUMS_NAME
         and artifact["public_url"] == "https://lajkto.eu/cath/downloads/" + PACKAGE,
         "Pinned APK identity is invalid")
    need(manifest["android"] == {"package": ANDROID_PACKAGE, "version_name": VERSION,
         "version_code": CODE, "publisher_certificate_sha256": CERTIFICATE_SHA}, "Android identity changed")
    source = manifest["source"]
    need(len(source["commit"]) == 40 and source["files"] == 625
         and valid_sha(source["manifest_sha256"]), "Exact source identity is invalid")
    required = {"build", "overview", "integration", "upgrade", "visual", "publication", "feed", "inherited_funded"}
    need(set(manifest["evidence"]) == required, "Required release evidence is incomplete")
    evidence = {key: bound_json(root, ref, ref["path"]) for key, ref in manifest["evidence"].items()}
    q = manifest["qualification"]
    need(all(q[key] == "passed" for key in ("status", "build_review", "overview_review", "integration_review", "upgrade_review")),
         "Qualification is incomplete")
    need(q["user_wallet_access"] is False and q["physical_device_test"] is False,
         "Qualification scope exceeds the reviewed isolated test")
    build = evidence["build"]
    need(build["schema"] == "cath-android-build-v1" and build["status"] == "signed-and-verified"
         and build["source"]["commit"] == source["commit"]
         and build["source"]["files"] == source["files"]
         and build["source"]["manifest_sha256"] == source["manifest_sha256"]
         and build["source"]["unchanged_during_build"] is True
         and build["source"]["unchanged_after_signing"] is True, "Build source differs")
    need(artifact_matches(build["artifact"], VERSION, CODE, artifact["sha256"], artifact["bytes"])
         and build["artifact"]["certificate_sha256"] == CERTIFICATE_SHA, "Signed artifact differs")
    stages = build["stages"]
    need(len(stages) == len(BUILD_STEPS) and {x["step"] for x in stages} == BUILD_STEPS,
         "Required build stages missing or duplicated")
    for row in stages:
        need(type(row["exit_code"]) is int and row["exit_code"] == 0, "A required build stage failed")
        name, digest = row["log_file"], row["log_sha256"]
        need(Path(name).name == name and valid_sha(digest), "Unexpected log identity")
        need(sha256(read_bounded(root, DIRECTORY + "/qa/logs/" + name)) == digest,
             "Retained execution log changed")
    need(build["signatures"]["v2"] is True and build["signatures"]["v3"] is True
         and build["signatures"]["certificate_sha256"] == CERTIFICATE_SHA,
         "Publisher signature differs")
    native = build["native_payload_preserved"]
    need(set(native) == set(NATIVE) and all(all(native[name].get(k) == v for k, v in expected.items())
         for name, expected in NATIVE.items()), "Native payload differs from the verified 1.0.37 runtime")
    need(build["apk_payload_unchanged_by_signing"]["all_equal"] is True,
         "Signing changed an APK payload entry")
    overview = evidence["overview"]
    need(overview["schema"] == "cath-android-138-regression-v1"
         and overview["status"] == "passed" and overview["source_commit"] == source["commit"],
         "Compact overview qualification differs")
    expected_tests = {"balance-snapshot-controller": 26, "compact-overview-three-languages": 14}
    tests = overview["tests"]
    need(len(tests) == 2 and {row["name"] for row in tests} == set(expected_tests),
         "Overview test inventory differs")
    for row in tests:
        need(row["passed"] == expected_tests[row["name"]] and row["failed"] == 0
             and row["skipped"] == 0 and type(row["exit_code"]) is int and row["exit_code"] == 0,
             "Overview tests failed or skipped")
        need(Path(row["log_file"]).name == row["log_file"], "Unexpected overview log path")
        log = read_bounded(root, DIRECTORY + "/qa/logs/" + row["log_file"])
        need(sha256(log) == row["log_sha256"], "Overview test log changed")
        if row["name"] == "compact-overview-three-languages":
            need(all(("PASS   : OverviewProof::compactLayoutAndCoherentAmounts(" + language + "-" + str(width) + ")").encode() in log
                     for language in ("cs", "en", "de") for width in (260, 300, 330, 900)),
                 "A language/width combination is missing")
    integration = evidence["integration"]
    need(integration["status"] == "passed" and integration["source_commit"] == source["commit"]
         and integration["build"]["source_commit"] == source["commit"]
         and type(integration["build"]["exit_code"]) is int and integration["build"]["exit_code"] == 0
         and type(integration["application_launch_exit_code"]) is int and integration["application_launch_exit_code"] == 0
         and integration["real_wallet_access"] is False
         and integration["mode"] == "actual full application built from exact candidate source using its layout-test mode",
         "Full application integration is incomplete")
    need(Path(integration["log_file"]).name == integration["log_file"]
         and sha256(read_bounded(root, DIRECTORY + "/qa/logs/" + integration["log_file"])) == integration["log_sha256"]
         and sha256(read_bounded(root, DIRECTORY + "/qa/logs/full-linux-build.log")) == integration["build"]["log_sha256"],
         "Full application execution logs changed")
    upgrade = evidence["upgrade"]
    need(upgrade["result"] == "passed" and upgrade["source_commit"] == source["commit"]
         and type(upgrade["controller_exit"]) is int and upgrade["controller_exit"] == 0,
         "Actual signed Android upgrade is incomplete")
    need(artifact_matches(upgrade["new_artifact"], VERSION, CODE, artifact["sha256"], artifact["bytes"])
         and upgrade["new_artifact"]["certificate_sha256"] == CERTIFICATE_SHA
         and artifact_matches(upgrade["old_artifact"], "1.0.37", 137, BASELINE_SHA, BASELINE_SIZE),
         "Upgrade did not use the exact public baseline and new signed APK")
    checks = upgrade["checks"]
    need(len(checks) == len(UPGRADE_CHECKS) and {x["id"] for x in checks} == UPGRADE_CHECKS
         and all(x["status"] == "pass" for x in checks), "Upgrade preservation checks failed")
    need(upgrade["scope"]["empty_wallet"] is True and upgrade["scope"]["physical_device"] is False
         and upgrade["scope"]["user_wallet_access"] is False
         and upgrade["scope"]["guest_network_egress_blocked"] is True,
         "Upgrade scope differs")
    visual = evidence["visual"]
    need(visual["schema"] == "cath-android-installed-ui-review-v1"
         and visual["source_commit"] == source["commit"] and visual["artifact_sha256"] == artifact["sha256"]
         and visual["reviewed"] is True and visual["actual_installed_apk"] is True
         and visual["version_label_visible"] == VERSION and visual["unlocked_overview_visible"] is True
         and visual["compact_overview_present"] is True and visual["physical_device"] is False,
         "Installed APK visual evidence is missing or overstated")
    need({row["name"] for row in visual["images"]} == {"old37-unlocked-overview.png", "new38-unlocked-overview.png"}
         and all(valid_sha(row["sha256"]) and row["bytes"] > 0 and row["actual_installed_apk"] is True for row in visual["images"])
         and "diagonal" in visual["limitation"].lower(), "Original installed screenshots or their limitation are missing")
    inherited = evidence["inherited_funded"]
    need(manifest["evidence"]["inherited_funded"] == {
         "path": "wallet-releases/1.0.37/funded-e2e-result.json",
         "sha256": "998bdb41a62e47c033dd249e5a5f9c168da588c81ff2d9aa01abaf3159814486"}
         and inherited["isolated"] is True and inherited["passed"] == len(inherited["checks"]) == 33,
         "Inherited native migration evidence differs")
    publication = evidence["publication"]
    need(publication["published"] is True and publication["version"] == VERSION
         and publication["source_commit"] == source["commit"] and publication["apk_sha256"] == artifact["sha256"]
         and publication["size"] == artifact["bytes"] and publication["live_sha256_verified"] is True,
         "Official publication proof differs")
    need(set(publication["feed"]) == {"cs", "en", "de"} and all(x == {"latest": VERSION,
         "path": "/cath/downloads/" + PACKAGE} for x in publication["feed"].values()),
         "Published Android channel differs")
    feed = evidence["feed"]
    channels = manifest["distribution"]["channels"]
    need(set(channels) == {"Android", "Windows", "AppImage", "Ubuntu22", "Debian11", "Debian13", "Unsupported"}
         and channels["Android"] == {"path": "/cath/downloads/" + PACKAGE, "version": VERSION},
         "Reviewed distribution channels are invalid")
    need(feed["passed"] is True and feed["same_shipping_parser"] is True
         and feed["source_commit"] == source["commit"] and set(feed["channels"]) == {"cs", "en", "de"}
         and all(row["http_status"] == 200 and row["exit"] == 0 and row["result"] == channels
                 for row in feed["channels"].values()), "Actual shipping selector proof differs")
    need(manifest["license"] == {"path": "LICENSE", "asset_name": LICENSE_NAME, "sha256": LICENSE_SHA}
         and sha256(read_bounded(root, "LICENSE")) == LICENSE_SHA, "License changed")
    need(manifest["distribution"]["feed_changed_by_mirror_workflow"] is False,
         "GitHub mirror must not mutate the official update feed")
    notes = manifest["release_notes"]
    need(notes == {"path": "Android-1.0.38-Release-Notes.md", "status": "ready"}, "Notes are not ready")
    body = read_bounded(root, notes["path"]).decode("utf-8")
    need("PENDING" not in body and "DRAFT" not in body and artifact["sha256"] in body and source["commit"] in body,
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
