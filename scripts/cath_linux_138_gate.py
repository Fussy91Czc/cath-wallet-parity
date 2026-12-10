#!/usr/bin/env python3
"""Verify reviewed Linux 1.0.38 package and upgrade evidence without execution."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys

from cath_android_135_gate import GateError, need, read_bounded, sha256, valid_sha

REPOSITORY = "Fussy91Czc/cath-wallet-parity"
VERSION = "1.0.38"
TAG = "cath-wallet-linux-v1.0.38"
STABLE_TAG = "cath-wallet-v1.0.27"
SOURCE_COMMIT = "828306a7cc193355b2cfb600d783cfec934a98b9"
SOURCE_TREE = "6be7db60695f673d9f50066cac1476d85d90c62b"
REPOSITORY_TREE = "345b60db15b14f27040a6012ff080c7dd81ef918"
RPC_SHA = "57940035c7388eb24704cc2fa132739f4c9cfdb0138f8b3a468f2126ba32aca5"
PATCH_SHA = "eb57edf74d27f343a3eb638ceb16aaff8e7cf335a7f3b0d49ef435bfdcf2e045"
README_SHA = "9a7dab6cdeb6b8800db6292499463236e13d91e16d6fd40b406f11b99b200ca8"
DEBIAN13_README_SHA = "13ce5c7bd60bcff3125efd4555370652c8447deff9b13db0bff584fdd25150ca"
LICENSE_NAME = "CATH-Wallet-LICENSE.txt"
LICENSE_SHA = "b83af3a1c567ec82f50432281812897e7c6f982d4a0188cc6fbecd3e1441eb2b"
SUMS_NAME = "CATH-Wallet-1.0.38-Linux-SHA256SUMS.txt"
DIRECTORY = "wallet-releases/1.0.38"
MANIFEST_PATH = DIRECTORY + "/linux-preview-manifest.json"
REVIEWED_MANIFEST_SHA = "8aee146effcdfff17846b6f70bedd23ae654abf07f292b78ebf506563e78b271"
CHANNELS = {
    "ubuntu22": {"name": "CATH-Wallet-1.0.38-Ubuntu22.04-amd64.deb", "profile": "portable"},
    "debian11": {"name": "CATH-Wallet-1.0.38-Linux-Legacy-Debian11-x86_64.tar.gz", "profile": "legacy"},
    "appimage": {"name": "CATH-Wallet-1.0.38-Linux-x86_64.AppImage", "profile": "portable"},
    "debian13": {"name": "CATH-Wallet-1.0.38-Debian13-amd64.deb", "profile": "portable"},
}
BASELINES = {
    "ubuntu22": {"name": "CATH-Wallet-1.0.34-Ubuntu22.04-amd64.deb", "bytes": 59840464,
                 "sha256": "a63d01f76170197a5a8dbee913086a85d94bf9edfbc8fb161b8ec7aadab3922a"},
    "debian11": {"name": "CATH-Wallet-1.0.34-Linux-Legacy-Debian11-x86_64.tar.gz", "bytes": 88222071,
                 "sha256": "51df7be16e78887746b43f8118a21f9fc507a866245dd616e920098cf0db5040"},
    "appimage": {"name": "CATH-Wallet-1.0.34-Linux-x86_64.AppImage", "bytes": 87955960,
                 "sha256": "8146ceca6f49e95199c2aa3e1ec95eae43b39ed166b877b6ef1e562e69e424fa"},
}


def bound_json(root, reference):
    need(set(reference) == {"path", "sha256"} and valid_sha(reference["sha256"]), "Invalid evidence reference")
    data = read_bounded(root, reference["path"])
    need(sha256(data) == reference["sha256"], "Reviewed evidence identity changed")
    return json.loads(data)


def verify_debian13(root, reference, artifacts, common_refs, log_digests):
    """Keep the new Debian 13 qualification distinct from the original triad."""
    qualification = bound_json(root, reference)
    artifact = artifacts["debian13"]
    identity = {k: artifact[k] for k in ("name", "bytes", "sha256")}
    need(qualification["schema"] == "cath-debian13-138-qualification-v1"
         and qualification["status"] == "passed" and qualification["source_commit"] == SOURCE_COMMIT
         and qualification["source_gui_tree"] == SOURCE_TREE
         and {k: qualification["artifact"][k] for k in identity} == identity
         and qualification["gui_sha256"] == artifact["gui_sha256"]
         and qualification["native_rpc_sha256"] == RPC_SHA
         and qualification["current_readme_sha256"] == DEBIAN13_README_SHA
         and qualification["current_readme_bytes"] == 4999
         and qualification["all_executables_libraries_launchers_match_qualified_ubuntu22"] is True,
         "Debian 13 qualification or exact artifact differs")
    references = qualification["evidence"]
    need(set(references) == {"package", "native_build", "gui_build", "payload_inventory", "root_installation",
                            "runtime", "execution", "visual", "defender", "clamav_rpc", "clamav_package"},
         "Debian 13 original evidence inventory is incomplete")
    parent = (root / reference["path"]).parent
    evidence = {}
    for key, ref in references.items():
        need(not Path(ref["path"]).is_absolute(), "Unexpected absolute Debian 13 reference")
        resolved = (parent / ref["path"]).resolve()
        need(resolved.is_relative_to(root), "Debian 13 evidence escapes the repository")
        evidence[key] = bound_json(root, {"path": resolved.relative_to(root).as_posix(), "sha256": ref["sha256"]})
    for key in ("gui_build", "native_build"):
        need(references[key]["sha256"] == common_refs[key]["sha256"], "Debian 13 reused build identity differs")
    passed_checks = {"normal_dpkg_installation", "actual_gui_update_url", "downloaded_full_candidate_exact_sha256",
                     "new_gui_unlock_visual_review", "same_original_password_address_contact", "same_key_file_bytes_and_inode",
                     "new_plan_endpoint_registered", "defender_new_rpc_no_detection", "clamav_rpc_and_package_no_detection"}
    need(all(qualification["checks"][k] is True for k in passed_checks)
         and all(qualification["checks"][k] is False for k in ("original_quarantined_binary_restored",
                 "protection_settings_changed", "real_wallet_access", "real_transaction_relay")),
         "Debian 13 qualification checks are incomplete")
    package = evidence["package"]
    need(package["schema"] == "cath-debian13-138-bundled-package-v1" and package["status"] == "passed"
         and package["source_commit"] == SOURCE_COMMIT
         and package["baseline_qualified_package"] == {k: artifacts["ubuntu22"][k] for k in identity}
         and {k: package["artifact"][k] for k in identity} == identity
         and package["changed_payload_paths"] == ["opt/cath-wallet/README.md"]
         and package["all_executables_libraries_launchers_identical_to_qualified_ubuntu22"] is True
         and package["current_readme_sha256"] == DEBIAN13_README_SHA
         and package["max_required_glibc"] == "2.30" and package["package_minimum_glibc"] == "2.41"
         and len(package["steps"]) == 2
         and all(type(s["exit"]) is int and s["exit"] == 0 and s["log_sha256"] in log_digests for s in package["steps"]),
         "Debian 13 serialized package or stage differs")
    inventory = evidence["payload_inventory"]
    for path, digest, size in (("README.md", DEBIAN13_README_SHA, 4999),
                              ("bin/cath-wallet", artifact["gui_sha256"], 14160552),
                              ("bin/cath-wallet-rpc", RPC_SHA, 24393144)):
        row = inventory["opt/cath-wallet/" + path]
        need(row["type"] == "file" and row["sha256"] == digest and row["bytes"] == size,
             "Debian 13 archive payload differs")
    installation = evidence["root_installation"]
    need(installation["schema"] == "cath-debian13-138-root-v1" and type(installation["exit"]) is int
         and installation["exit"] == 0 and installation["log_sha256"] in log_digests
         and installation["isolated_mount_pid_namespace"] is True
         and installation["signature_checks_disabled"] is False and installation["host_packages_installed"] is False,
         "Debian 13 isolated installation failed")
    runtime, execution, visual = (evidence[k] for k in ("runtime", "execution", "visual"))
    need(runtime["schema"] == "cath-debian13-upgrade-138-v1" and runtime["channel"] == "debian13"
         and runtime["old_version"] == "1.0.34" and runtime["new_version"] == VERSION
         and runtime["source_commit"] == SOURCE_COMMIT and runtime["baseline"] == BASELINES["ubuntu22"]
         and runtime["glibc"] == "glibc 2.41"
         and {k: runtime["candidate"][k] for k in identity} == identity
         and runtime["candidate"]["gui_sha256"] == artifact["gui_sha256"]
         and runtime["candidate"]["native_rpc_sha256"] == RPC_SHA,
         "Debian 13 actual runtime or documented safe baseline differs")
    required_runtime = {"higher_other_channel_not_selected", "download_installed_or_replaced", "same_key_bytes_and_inode",
                        "same_address_and_contact", "same_original_password", "zero_balance",
                        "normal_new_gui_alive_after_unlock_actions", "fixture_tls", "only_loopback_network",
                        "mount_pid_network_isolation", "whole_plan_endpoint_registered", "invalid_empty_plan_rejected"}
    need(all(runtime[k] is True for k in required_runtime)
         and runtime["complete_download_sha256"] == artifact["sha256"]
         and runtime["installed_gui_sha256"] == artifact["gui_sha256"] and runtime["native_rpc_sha256"] == RPC_SHA
         and runtime["actual_old_gui_update_url"] == artifact["public_url"]
         and runtime["real_wallet_access"] is False and runtime["real_transaction_relay"] is False,
         "Debian 13 actual installed-upgrade preservation checks failed")
    need(type(execution["exit_code"]) is int and execution["exit_code"] == 0 and execution["timeout"] is False
         and execution["candidate_sha256"] == artifact["sha256"] and execution["log_sha256"] in log_digests,
         "Debian 13 runtime controller failed")
    images = {row["path"]: row["sha256"] for row in runtime["screenshots"]}
    need(visual["schema"] == "cath-debian13-138-visual-review-v1" and visual["status"] == "passed"
         and visual["candidate_sha256"] == artifact["sha256"]
         and visual["runtime_receipt_sha256"] == references["runtime"]["sha256"]
         and visual["screenshots"] == {name: images[name] for name in ("update-offer.png", "new-unlocked.png")},
         "Debian 13 direct image review differs")
    defender = evidence["defender"]
    need(defender["schema"] == "cath-linux138-defender-scan-v1" and defender["status"] == "no-detection"
         and type(defender["scan_exit_code"]) is int and defender["scan_exit_code"] == 0
         and defender["artifact"]["sha256"] == RPC_SHA and defender["artifact"]["bytes"] == 24393144
         and defender["copy_exists_after"] is True and defender["copy_sha256_after"] == RPC_SHA
         and defender["detections"] == [] and defender["threats"] == []
         and defender["protection_settings_changed"] is False and defender["quarantine_restored"] is False
         and defender["log_sha256"] in log_digests
         and all(defender[state][key] is True for state in ("before", "after")
                 for key in ("AntivirusEnabled", "RealTimeProtectionEnabled", "AMServiceEnabled")),
         "Debian 13 replacement RPC Defender scan or normal protections differ")
    for key, digest, size in (("clamav_rpc", RPC_SHA, 24393144),
                              ("clamav_package", artifact["sha256"], artifact["bytes"])):
        scan = evidence[key]
        need(scan["schema"] == "cath-debian13-138-clamav-scan-v1" and scan["status"] == "no-detection"
             and type(scan["exit_code"]) is int and scan["exit_code"] == 0
             and scan["artifact"]["sha256"] == digest and scan["artifact"]["bytes"] == size
             and scan["artifact_unchanged"] is True and scan["payload_executed"] is False
             and scan["protection_settings_changed"] is False and scan["log_sha256"] in log_digests
             and len(scan["databases"]) == 3 and all(d["signature_verified"] is True for d in scan["databases"]),
             "Debian 13 exact-byte ClamAV scan differs")


def verify_local(root):
    root = Path(root).resolve()
    need(valid_sha(REVIEWED_MANIFEST_SHA), "Final Linux review and immutable manifest pin are incomplete")
    raw = read_bounded(root, MANIFEST_PATH)
    need(sha256(raw) == REVIEWED_MANIFEST_SHA, "Reviewed Linux manifest identity changed")
    manifest = json.loads(raw)
    need(manifest["schema"] == "cath-linux-138-preview-v1" and manifest["repository"] == REPOSITORY
         and manifest["version"] == VERSION and manifest["tag"] == TAG,
         "Unexpected Linux release identity")
    need(manifest["prerelease"] is True and manifest["make_latest"] is False
         and manifest["latest_stable_must_remain"] == STABLE_TAG, "Preview/latest policy changed")
    need(manifest["source"] == {"commit": SOURCE_COMMIT, "tree": SOURCE_TREE, "files": 625},
         "Built GUI source identity changed")
    q = manifest["qualification"]
    need(all(q[key] == "passed" for key in ("status", "build_review", "packaging_review", "upgrade_review", "visual_review")),
         "A Linux qualification remains incomplete")
    need(isinstance(q["reviewer"], str) and q["reviewer"].strip(), "Release reviewer is missing")
    rows = manifest["artifacts"]
    need(len(rows) == 4 and {row["channel"] for row in rows} == set(CHANNELS), "Exactly four Linux artifacts are required")
    artifacts = {row["channel"]: row for row in rows}
    for channel, row in artifacts.items():
        need(row["name"] == CHANNELS[channel]["name"]
             and row["public_url"] == "https://lajkto.eu/cath/downloads/" + row["name"]
             and type(row["bytes"]) is int and 1024 < row["bytes"] <= 256 * 1024 * 1024
             and valid_sha(row["sha256"]) and valid_sha(row["gui_sha256"]), "Invalid Linux artifact identity")
    need(manifest["checksums_name"] == SUMS_NAME, "Unexpected checksum asset")
    need(manifest["package_readme"] == {"path": DIRECTORY + "/linux-package-README.md", "sha256": README_SHA}
         and sha256(read_bounded(root, manifest["package_readme"]["path"])) == README_SHA,
         "Current packaged documentation differs from the reviewed translation")
    refs = manifest["evidence"]
    need(set(refs) == {"gui_build", "native_build", "packaging", "serialized", "qualification", "visual", "channels", "debian13", "publication", "feed"},
         "Required Linux evidence is missing")
    gui = bound_json(root, refs["gui_build"])
    native = bound_json(root, refs["native_build"])
    packaging = bound_json(root, refs["packaging"])
    serialized = bound_json(root, refs["serialized"])
    logs = manifest["execution_logs"]
    need(isinstance(logs, list) and len({r["path"] for r in logs}) == len(logs), "Duplicate or missing execution log paths")
    log_digests = set()
    for ref in logs:
        need(valid_sha(ref["sha256"]) and sha256(read_bounded(root, ref["path"])) == ref["sha256"],
             "Retained Linux execution log changed")
        log_digests.add(ref["sha256"])
    need(gui["schema"] == "cath-linux138-gui-build-v1" and gui["status"] == "passed"
         and gui["source_commit"] == SOURCE_COMMIT and gui["source_tree"] == REPOSITORY_TREE,
         "GUI build source or result differs")
    required_stages = {profile + "-" + step for profile in ("legacy", "portable") for step in ("configure", "build", "tests")}
    need(len(gui["stages"]) == 6 and {x["name"] for x in gui["stages"]} == required_stages,
         "Linux GUI build stages are incomplete")
    for stage in gui["stages"]:
        need(type(stage["exit"]) is int and stage["exit"] == 0 and stage["log_sha256"] in log_digests,
             "A GUI build stage failed or its execution log is missing")
    need(set(gui["profiles"]) == {"legacy", "portable"}, "Both Linux profiles are required")
    for channel, artifact in artifacts.items():
        profile = gui["profiles"][CHANNELS[channel]["profile"]]
        need(profile["sha256"] == artifact["gui_sha256"] and profile["legacy"] is (channel == "debian11")
             and tuple(map(int, profile["max_glibc"].split("."))) <= (2, 31), "Linux GUI profile or compatibility differs")
    need(native["schema"] == "cath-linux138-native-build-v1" and type(native["exit"]) is int and native["exit"] == 0
         and native["source_base"] == "8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03"
         and native["patch_sha256"] == PATCH_SHA and native["sha256"] == RPC_SHA
         and native["bytes"] == 24393144 and native["network"] == "mainnet" and native["pq_release_height"] == 4657
         and tuple(map(int, native["max_glibc"].split("."))) <= (2, 31)
         and native["log_sha256"] in log_digests, "Native whole-plan RPC build differs")
    need(packaging["schema"] == "cath-linux-138-packages-v1" and packaging["status"] == "passed"
         and packaging["source_commit"] == SOURCE_COMMIT and packaging["native_rpc_sha256"] == RPC_SHA
         and packaging["build_receipt_sha256"] == refs["gui_build"]["sha256"]
         and packaging["native_build_receipt_sha256"] == refs["native_build"]["sha256"]
         and packaging["package_payloads_executed"] is False, "Packaging evidence differs")
    need({k.lower(): v for k, v in packaging["baselines"].items()} == BASELINES, "Public baseline identity changed")
    required_package_stages = {"deb-extract", "deb-build", "appimage-extract", "appimage-owner", "appimage-pack"}
    need(len(packaging["stages"]) == 5 and {x["name"] for x in packaging["stages"]} == required_package_stages,
         "Package build stages are incomplete")
    for stage in packaging["stages"]:
        need(type(stage["exit_code"]) is int and stage["exit_code"] == 0 and stage["log_sha256"] in log_digests,
             "Package creation failed or its execution log is missing")
    expected_assets = {c: {"name": a["name"], "bytes": a["bytes"], "sha256": a["sha256"]} for c, a in artifacts.items()}
    original_three_assets = {c: expected_assets[c] for c in BASELINES}
    for receipt in (packaging, serialized):
        need(len(receipt["assets"]) == 3 and {x["channel"].lower(): {k: x[k] for k in ("name", "bytes", "sha256")}
             for x in receipt["assets"]} == original_three_assets, "Serialized package identity changed")
    need(serialized["schema"] == "cath-linux-138-serialized-package-verification-v1"
         and serialized["status"] == "passed" and serialized["source_commit"] == SOURCE_COMMIT
         and serialized["package_payloads_executed"] is False and serialized["network_used"] is False
         and serialized["finalized_build_receipt_sha256"] == refs["gui_build"]["sha256"]
         and serialized["package_receipt_sha256"] == refs["packaging"]["sha256"],
         "Independent archive verification is incomplete")
    checks = {k.lower(): v for k, v in serialized["checks"].items()}
    need(set(checks) == set(BASELINES), "Original archive checks omit a channel")
    for channel, check in checks.items():
        prefix = "opt/cath-wallet/" if channel == "ubuntu22" else ""
        need(check["changed_paths"] == [prefix + "README.md", prefix + "bin/cath-wallet", prefix + "bin/cath-wallet-rpc"]
             and check["rpc_sha256"] == RPC_SHA and check["gui_sha256"] == artifacts[channel]["gui_sha256"]
             and check["readme_sha256"] == README_SHA
             and all(check[k] is True for k in ("mode_and_ownership_preserved", "links_and_other_payloads_preserved", "all_other_entries_identical")),
             "Unexpected serialized payload or metadata change")
    appimage = checks["appimage"]
    need(appimage["runtime_code_unchanged"] is True and appimage["runtime_prefix_changed_only_in_digest"] is True
         and appimage["signature_and_update_metadata_empty"] is True
         and appimage["digest_md5"]["old_valid"] is True and appimage["digest_md5"]["new_valid"] is True
         and appimage["digest_md5"]["new_stored"] == appimage["digest_md5"]["new_calculated"],
         "AppImage runtime or embedded digest differs")
    need(set(refs["channels"]) == set(BASELINES), "Original upgrade qualification must cover its three packages")
    qualification = bound_json(root, refs["qualification"])
    visual_review = bound_json(root, refs["visual"])
    need(qualification["schema"] == "cath-linux138-final-package-qualification-v1" and qualification["status"] == "passed"
         and qualification["new_readme_sha256"] == README_SHA
         and qualification["serialized_verification_sha256"] == refs["serialized"]["sha256"]
         and qualification["visual_review_sha256"] == refs["visual"]["sha256"],
         "Final archive qualification differs")
    need(len(qualification["steps"]) == 5 and all(type(row["exit"]) is int and row["exit"] == 0
         and row["log_sha256"] in log_digests for row in qualification["steps"]), "A final archive stage failed or lacks its log")
    need(visual_review["schema"] == "cath-linux138-final-visual-review-v1" and visual_review["status"] == "passed"
         and set(visual_review["cases"]) == set(BASELINES)
         and visual_review["method"] == "Direct view_image inspection of exact identical PNG bytes; final archive upgrades regenerated matching screenshots.",
         "Actual original-image review is missing")
    for channel, channel_refs in refs["channels"].items():
        runtime = bound_json(root, channel_refs["runtime"])
        execution = bound_json(root, channel_refs["execution"])
        visual = visual_review["cases"][channel]
        artifact = artifacts[channel]
        need(runtime["schema"] == "cath-linux-upgrade-138-v1" and runtime["channel"] == channel
             and runtime["old_version"] == "1.0.34" and runtime["new_version"] == VERSION
             and runtime["source_commit"] == SOURCE_COMMIT and runtime["baseline"] == BASELINES[channel]
             and {k: runtime["candidate"][k] for k in ("name", "bytes", "sha256")} == expected_assets[channel]
             and runtime["candidate"]["gui_sha256"] == artifact["gui_sha256"], "Actual upgrade artifact identity differs")
        required_runtime = {"higher_other_channel_not_selected", "download_installed_or_replaced", "same_key_bytes_and_inode",
                            "same_address_and_contact", "same_original_password", "zero_balance",
                            "normal_new_gui_alive_after_unlock_actions", "fixture_tls", "only_loopback_network",
                            "whole_plan_endpoint_registered", "invalid_empty_plan_rejected"}
        need(all(runtime[k] is True for k in required_runtime)
             and runtime["complete_download_sha256"] == artifact["sha256"]
             and runtime["installed_gui_sha256"] == artifact["gui_sha256"] and runtime["native_rpc_sha256"] == RPC_SHA
             and runtime["actual_old_gui_update_url"] == artifact["public_url"]
             and runtime["real_wallet_access"] is False and runtime["real_transaction_relay"] is False,
             "Isolated installed-upgrade preservation checks failed")
        need(type(execution["exit_code"]) is int and execution["exit_code"] == 0 and execution["timeout"] is False
             and execution["candidate_sha256"] == artifact["sha256"] and execution["log_sha256"] in log_digests,
             "Upgrade controller execution failed")
        images = {row["path"]: row["sha256"] for row in runtime["screenshots"]}
        need(visual["passed"] is True and visual["candidate_sha256"] == artifact["sha256"]
             and visual["runtime_receipt_sha256"] == channel_refs["runtime"]["sha256"]
             and visual["execution_receipt_sha256"] == channel_refs["execution"]["sha256"]
             and visual["screenshots"] == {name: images[name] for name in ("update-offer.png", "new-unlocked.png")},
             "Independent original-image review is missing or not bound to this upgrade")
    verify_debian13(root, refs["debian13"], artifacts, refs, log_digests)
    publication = bound_json(root, refs["publication"])
    need(publication["published"] is True and publication["version"] == VERSION
         and publication["source_commit"] == SOURCE_COMMIT and publication["live_sha256_verified"] is True
         and {r["channel"].lower(): {k: r[k] for k in ("name", "bytes", "sha256")} for r in publication["artifacts"]} == expected_assets,
         "Public Linux download verification differs")
    feed = bound_json(root, refs["feed"])
    need(feed["passed"] is True and feed["same_shipping_parser"] is True and feed["source_commit"] == SOURCE_COMMIT
         and set(feed["channels"]) == {"cs", "en", "de"}, "Live shipping selector qualification is incomplete")
    for language in feed["channels"].values():
        need(language["http_status"] == 200 and language["exit"] == 0, "A live language feed failed")
        for channel, name in (("Ubuntu22", "ubuntu22"), ("Debian11", "debian11"), ("AppImage", "appimage"), ("Debian13", "debian13")):
            need(language["result"][channel] == {"path": "/cath/downloads/" + artifacts[name]["name"], "version": VERSION},
                 "Live Linux updater selected a different package")
    need(manifest["license"] == {"path": "LICENSE", "asset_name": LICENSE_NAME, "sha256": LICENSE_SHA}
         and sha256(read_bounded(root, "LICENSE")) == LICENSE_SHA, "License changed")
    need(manifest["distribution"]["feed_changed_by_mirror_workflow"] is False,
         "The mirror workflow must not change the official update feed")
    notes = manifest["release_notes"]
    need(notes["path"] == "Linux-1.0.38-Release-Notes.md" and notes["status"] == "ready", "Linux notes are not ready")
    body = read_bounded(root, notes["path"])
    need(sha256(body) == notes["sha256"], "Reviewed Linux notes changed")
    body = body.decode("utf-8")
    need("PENDING" not in body and "DRAFT" not in body and SOURCE_COMMIT in body
         and all(row["sha256"] in body for row in artifacts.values()), "Linux notes omit final identities")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    manifest = verify_local(parser.parse_args().repo_root)
    print(json.dumps({"local_evidence_gate": "satisfied", "tag": TAG,
                      "network_actions": False, "publication_performed": False}))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print("BLOCKED:", str(error) if isinstance(error, GateError) else type(error).__name__, file=sys.stderr)
        raise SystemExit(1)
