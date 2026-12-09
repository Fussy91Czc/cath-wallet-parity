#!/usr/bin/env python3
"""Fail closed on incomplete or mismatched Linux 1.0.34 release evidence.

Reads repository evidence only. No packages are executed or downloaded, no
network operation occurs, and no release/page is created by this module.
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
VERSION = "1.0.34"
TAG = "cath-wallet-linux-v1.0.34"
STABLE_TAG = "cath-wallet-v1.0.27"
SOURCE_COMMIT = "0216ee347155699b2cfe88f0766c66857ae84d78"
SOURCE_TREE = "c9659352cb61de7afa35e0ee51c6b4cd139de0ba"
RPC_SHA = "4ae474c5413f5025836d3e97a870adaca0ffdf2321984a06b339799b76ff39e5"
LICENSE_NAME = "CATH-Wallet-LICENSE.txt"
LICENSE_SHA = "b83af3a1c567ec82f50432281812897e7c6f982d4a0188cc6fbecd3e1441eb2b"
SUMS_NAME = "CATH-Wallet-1.0.34-Linux-SHA256SUMS.txt"
DIGEST_SOURCE = "https://github.com/AppImage/appimagetool/blob/11d54c9acc7f246df1398050a4b880314ac76862/src/digest.c"
DIRECTORY = "wallet-releases/1.0.34"
MANIFEST_PATH = DIRECTORY + "/linux-preview-manifest.json"
CHANNELS = {
    "ubuntu22": {"receipt_key": "Ubuntu22", "profile": "portable", "name": "CATH-Wallet-1.0.34-Ubuntu22.04-amd64.deb",
                 "baseline_bytes": 59823256, "baseline_sha256": "75c8887955ce8d10ded4bc36bb31ea41f09fc0be16551589b92898ad1b920325",
                 "gui_path": "opt/cath-wallet/bin/cath-wallet"},
    "debian11": {"receipt_key": "Debian11", "profile": "legacy", "name": "CATH-Wallet-1.0.34-Linux-Legacy-Debian11-x86_64.tar.gz",
                 "baseline_bytes": 89472366, "baseline_sha256": "bd330647d6a9c25d4664436306bbe08ef4a0e390ad2fd53932269d11fbff7b52",
                 "gui_path": "bin/cath-wallet"},
    "appimage": {"receipt_key": "AppImage", "profile": "portable", "name": "CATH-Wallet-1.0.34-Linux-x86_64.AppImage",
                 "baseline_bytes": 79788536, "baseline_sha256": "901885f0fb50722b6e5f82f58d51fb12c827951b87e46ed194892d7cbce00e6c",
                 "gui_path": "bin/cath-wallet"},
}
REQUIRED_IMAGES = {"update-offer.png", "new-unlocked.png"}


class GateError(Exception):
    pass


def need(condition, message):
    if not condition:
        raise GateError(message)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def valid_sha(value):
    return isinstance(value, str) and re.fullmatch(r"[a-f0-9]{64}", value) is not None


def read_bounded(root, relative, maximum=4 * 1024 * 1024):
    need(isinstance(relative, str) and bool(relative), "Repository evidence path is missing")
    path = Path(relative)
    need(not path.is_absolute() and ".." not in path.parts, "Evidence path is not repository-relative")
    resolved = (Path(root) / path).resolve()
    need(resolved.is_relative_to(Path(root).resolve()), "Evidence resolves outside the repository")
    need(resolved.is_file() and resolved.stat().st_size <= maximum, "Required evidence file is missing or oversized")
    return resolved.read_bytes()


def bound_json(root, reference):
    need(isinstance(reference, dict) and isinstance(reference.get("path"), str)
         and reference["path"].startswith(DIRECTORY + "/") and valid_sha(reference.get("sha256")),
         "Evidence identity is pending or malformed")
    data = read_bounded(root, reference["path"])
    need(sha256(data) == reference["sha256"], "Pinned evidence bytes changed")
    value = json.loads(data)
    need(isinstance(value, dict), "Evidence is not an object")
    return value


def successful_stages(root, value, required, log_directory):
    rows = value.get("stages")
    need(isinstance(rows, list) and all(isinstance(row, dict) for row in rows), "Build/package stages are absent")
    names = [row.get("name") for row in rows]
    need(len(names) == len(set(names)) and required.issubset(names), "Required stages are missing or duplicated")
    need(all(type(row.get("exit_code")) is int and row["exit_code"] == 0
             and valid_sha(row.get("log_sha256", row.get("sha256"))) for row in rows),
         "A required build/package stage failed or lacks its original log hash")
    for row in rows:
        name = row.get("log", row["name"] + ".log")
        need(isinstance(name, str) and Path(name).name == name, "Stage log name is malformed")
        data = read_bounded(root, str(Path(log_directory) / name), 16 * 1024 * 1024)
        need(sha256(data) == row.get("log_sha256", row.get("sha256")), "Original stage log bytes changed")


def verify_source_manifest(root, original, original_reference):
    source = original.get("source_manifest", {})
    need(source.get("files") == 615 and source.get("tree") == SOURCE_TREE and valid_sha(source.get("sha256"))
         and source.get("path") == "source-manifest.json", "Original build source verification is missing")
    path = str(Path(original_reference["path"]).parent / source["path"])
    manifest = bound_json(root, {"path": path, "sha256": source["sha256"]})
    need(manifest.get("commit") == SOURCE_COMMIT and manifest.get("tree") == SOURCE_TREE,
         "Original source manifest describes other source")
    rows = manifest.get("files")
    need(isinstance(rows, list) and len(rows) == 615 and all(isinstance(row, dict) for row in rows),
         "Original source inventory is incomplete")
    paths = [row.get("path") for row in rows]
    need(len(set(paths)) == len(paths), "Original source inventory repeats paths")
    for row in rows:
        need(isinstance(row.get("path"), str) and row["path"].startswith("wallet/android/")
             and row.get("mode") in ("100644", "100755") and valid_sha(row.get("sha256"))
             and re.fullmatch(r"[a-f0-9]{40}", row.get("git_blob", "")) is not None,
             "Malformed original source identity")
        data = read_bounded(root, row["path"], 16 * 1024 * 1024)
        need(type(row.get("bytes")) is int and len(data) == row["bytes"] and sha256(data) == row["sha256"]
             and hashlib.sha1(b"blob " + str(len(data)).encode() + b"\x00" + data).hexdigest() == row["git_blob"],
             "Checkout source differs from the original build source bytes")


def baseline(channel):
    item = CHANNELS[channel]
    return {"name": item["name"].replace(VERSION, "1.0.33"),
            "bytes": item["baseline_bytes"], "sha256": item["baseline_sha256"]}


def artifact_identity(row):
    return {key: row[key] for key in ("name", "bytes", "sha256")}


def verify_visual(root, channel, artifact, runtime, runtime_sha, visual, reviewer):
    need(visual.get("schema") == "cath-linux-134-visual-review-v1" and visual.get("status") == "passed"
         and visual.get("channel") == channel and visual.get("reviewer") == reviewer,
         "Completed independent visual review is missing")
    need(visual.get("runtime_receipt_sha256") == runtime_sha and visual.get("candidate_sha256") == artifact["sha256"],
         "Visual review describes a different runtime receipt or package")
    conclusions = visual.get("conclusions", {})
    need(all(conclusions.get(key) is True for key in
             ("old_update_offer_is_134", "new_wallet_unlocked", "unverified_values_not_mislabeled")),
         "Actual update offer/unlocked-wallet visual conclusions are incomplete")
    original_rows = runtime.get("screenshots")
    need(isinstance(original_rows, list) and all(isinstance(row, dict) for row in original_rows),
         "Original runtime image inventory is absent")
    originals = {row.get("path"): row for row in original_rows}
    need(len(originals) == len(original_rows) and REQUIRED_IMAGES.issubset(originals),
         "Required original runtime images are missing or duplicated")
    rows = visual.get("images")
    need(isinstance(rows, list) and all(isinstance(row, dict) for row in rows), "Reviewed images are absent")
    names = [row.get("name") for row in rows]
    need(len(names) == len(set(names)) and REQUIRED_IMAGES.issubset(names), "Required images are not independently reviewed")
    for row in rows:
        need(row["name"] in originals and row.get("reviewed") is True
             and isinstance(row.get("path"), str) and row["path"].startswith(DIRECTORY + "/"),
             "Reviewed image has no matching original runtime capture")
        old = originals[row["name"]]
        data = read_bounded(root, row["path"], 16 * 1024 * 1024)
        need(valid_sha(row.get("sha256")) and row["sha256"] == old.get("sha256") == sha256(data)
             and type(row.get("bytes")) is int and row["bytes"] == old.get("bytes") == len(data),
             "Original runtime screenshot bytes changed")
        need(len(data) >= 24 and data[:8] == b"\x89PNG\r\n\x1a\n" and data[12:16] == b"IHDR", "Screenshot is not PNG")
        width, height = struct.unpack(">II", data[16:24])
        need(width == row.get("width") and height == row.get("height") and width >= 400 and height >= 300,
             "Original screenshot dimensions differ")


def verify_runtime(root, channel, artifact, reference, reviewer):
    runtime = bound_json(root, reference["runtime"])
    execution = bound_json(root, reference["execution"])
    need(runtime.get("schema") == "cath-linux-upgrade-134-v1" and runtime.get("channel") == channel
         and runtime.get("old_version") == "1.0.33" and runtime.get("new_version") == VERSION
         and runtime.get("source_commit") == SOURCE_COMMIT, "Runtime evidence describes another upgrade")
    need(runtime.get("baseline") == baseline(channel), "Runtime evidence used a different public baseline")
    need(runtime.get("candidate") == {**artifact_identity(artifact), "gui_sha256": artifact["gui_sha256"]},
         "Runtime did not test the exact reviewed candidate")
    need(type(execution.get("exit_code")) is int and execution["exit_code"] == 0
         and execution.get("timeout") is False and execution.get("published") is False
         and execution.get("candidate_sha256") == artifact["sha256"] and valid_sha(execution.get("log_sha256")),
         "Runtime controller failed, timed out or lacks exact execution evidence")
    need(runtime.get("actual_old_gui_update_url") == artifact["public_url"]
         and runtime.get("complete_download_sha256") == artifact["sha256"]
         and runtime.get("installed_gui_sha256") == artifact["gui_sha256"]
         and runtime.get("native_rpc_sha256") == RPC_SHA, "Updater/download/installed byte identities differ")
    for key in ("higher_other_channel_not_selected", "download_installed_or_replaced", "same_key_bytes_and_inode",
                "same_address_and_contact", "same_original_password", "zero_balance",
                "normal_new_gui_alive_after_unlock_actions", "fixture_tls", "only_loopback_network"):
        need(runtime.get(key) is True, "Required runtime/data-preservation assertion is absent: " + key)
    for key in ("real_browser_automated", "real_wallet_access", "real_transaction_relay", "funded_migration_test",
                "appimage_fuse_test", "publication_performed"):
        need(runtime.get(key) is False, "Runtime evidence exceeds the reviewed controlled-QA scope: " + key)
    need(not any(key in runtime or key in execution for key in ("error", "failure", "failure_type")),
         "Runtime evidence still contains a failure")
    # Original receipts intentionally retain visual_review=pending. Only the
    # separate hash-bound review below can qualify the captured GUI state.
    visual = bound_json(root, reference["visual"])
    verify_visual(root, channel, artifact, runtime, reference["runtime"]["sha256"], visual, reviewer)


def verify_serialized_packages(root, value, artifacts, build, packaging, evidence):
    """Bind independent final-archive verification, including AppImage metadata."""
    need(value.get("schema") == "cath-linux-134-serialized-package-verification-v1" and value.get("status") == "passed",
         "Independent serialized-package verification is missing")
    need(value.get("source_commit") == SOURCE_COMMIT and value.get("package_payloads_executed") is False
         and value.get("network_used") is False and "error" not in value
         and value.get("finalized_build_receipt_sha256") == evidence["build"]["sha256"]
         and value.get("package_receipt_sha256") == evidence["packaging"]["sha256"],
         "Serialized-package evidence describes other source/runtime bytes")
    need(value.get("assets") == packaging["assets"], "Serialized verification used other final archives")
    need(value.get("finalized_gui_profiles") == {
        name: {key: profile[key] for key in ("sha256", "bytes", "legacy")}
        for name, profile in build["profiles"].items()}, "Serialized verification used other GUI profiles")
    checks = value.get("checks", {})
    need(set(checks) == {item["receipt_key"] for item in CHANNELS.values()}, "Serialized-package channels differ")
    for channel, artifact in artifacts.items():
        info = CHANNELS[channel]
        row = checks[info["receipt_key"]]
        gui = info["gui_path"]
        need(row.get("gui_sha256") == artifact["gui_sha256"] and row.get("rpc_sha256") == RPC_SHA
             and row.get("gui_bytes") == build["profiles"][info["profile"]]["bytes"]
             and row.get("changed_paths") == [gui], "Serialized-package payload identities differ")
        for key in ("mode_and_ownership_preserved", "links_and_other_payloads_preserved", "all_other_entries_identical"):
            need(row.get(key) is True, "Serialized-package preservation check is incomplete: " + key)
        inventories = row.get("inventories", {})
        need(set(inventories) == {"before", "after"}, "Serialized inventories are missing")
        decoded = {}
        for label, ref in inventories.items():
            need(isinstance(ref.get("name"), str) and Path(ref["name"]).name == ref["name"],
                 "Serialized inventory filename is malformed")
            path = str(Path(evidence["serialized_packages"]["path"]).parent / ref["name"])
            decoded[label] = bound_json(root, {"path": path, "sha256": ref.get("sha256")})
        before, after = decoded["before"], decoded["after"]
        need(set(before) == set(after) and len(after) == row.get("entries") and gui in before,
             "Serialized inventory paths/count differ")
        need([name for name in before if before[name] != after[name]] == [gui],
             "Serialized inventories contain an unexpected payload/metadata change")
        need(after[gui].get("sha256") == artifact["gui_sha256"] and after[gui].get("bytes") == row["gui_bytes"]
             and after[gui].get("type") == "file", "Serialized GUI inventory differs from the built profile")
        ignored = {"bytes", "sha256", "md5"}
        need({key: item for key, item in before[gui].items() if key not in ignored}
             == {key: item for key, item in after[gui].items() if key not in ignored},
             "GUI permissions, ownership, links or other metadata changed")
        rpc = str(Path(gui).with_name("cath-wallet-rpc"))
        need(after.get(rpc, {}).get("sha256") == RPC_SHA and after[rpc].get("type") == "file",
             "Serialized native RPC identity changed")
        if channel == "ubuntu22":
            need(row.get("control_change") == "Version only; all other control entries/metadata preserved",
                 "DEB control changes exceed the version")
        if channel == "debian11":
            name = row.get("serialized_root_directory")
            need(isinstance(name, str) and Path(name).name == name and VERSION in name and "1.0.33" not in name,
                 "Legacy archive root directory was not updated")
        if channel == "appimage":
            correction = packaging["appimage_digest_correction"]
            comparison = packaging["comparisons"]["AppImage"]
            for key in ("runtime_prefix_bytes", "baseline_runtime_prefix_sha256", "candidate_runtime_prefix_sha256",
                        "normalized_runtime_prefix_sha256"):
                need(row.get(key) == comparison[key], "Independent AppImage runtime prefix verification differs")
            need(row.get("runtime_prefix_changed_only_in_digest") is True and row.get("runtime_code_unchanged") is True
                 and row.get("signature_and_update_metadata_empty") is True,
                 "AppImage runtime/signature/update metadata changed beyond the reviewed digest correction")
            metadata = row.get("embedded_metadata", {})
            need(set(metadata) == {".sha256_sig", ".sig_key", ".digest_md5", ".upd_info"}, "AppImage metadata sections differ")
            for name, section in metadata.items():
                need(type(section.get("offset")) is int and type(section.get("bytes")) is int
                     and 0 < section["offset"] < section["offset"] + section["bytes"] <= row["runtime_prefix_bytes"],
                     "AppImage metadata section range is invalid")
                if name != ".digest_md5":
                    need(section.get("nonzero_bytes") == 0, "AppImage signature/update metadata is unexpectedly populated")
            digest = row.get("digest_md5", {})
            need(digest.get("algorithm_source") == DIGEST_SOURCE and digest.get("old_valid") is True
                 and digest.get("new_valid") is True and digest.get("bytes") == 16
                 and digest.get("offset") == correction["offset"] == metadata[".digest_md5"]["offset"]
                 and digest.get("old_stored") == digest.get("old_calculated") == correction["old_stored"]
                 and digest.get("new_stored") == digest.get("new_calculated") == correction["new_stored"]
                 == metadata[".digest_md5"].get("stored_hex") and metadata[".digest_md5"]["bytes"] == 16,
                 "AppImage legacy digest is stale or unverified")


def verify_packaging(root, packaging, artifacts, build, evidence):
    original = bound_json(root, evidence["original_packaging"])
    for value in (original, packaging):
        need(value.get("schema") == "cath-linux-134-packages-v1" and value.get("status") == "passed"
             and value.get("source_commit") == SOURCE_COMMIT and value.get("native_rpc_sha256") == RPC_SHA
             and value.get("build_receipt_sha256") == evidence["build"]["sha256"]
             and value.get("package_payloads_executed") is False and "error" not in value,
             "Packaging evidence is incomplete or bound to other build bytes")
    successful_stages(root, original, {"deb-extract", "deb-build", "appimage-extract", "appimage-owner", "appimage-pack"},
                      Path(evidence["original_packaging"]["path"]).parent)
    inherited = packaging.get("inherited_packaging_evidence", {})
    need(inherited == {"receipt": "source-package-receipt.json", "sha256": evidence["original_packaging"]["sha256"],
                       "stages_rerun": False, "input_candidates_retained_unchanged": True},
         "AppImage correction is not bound to retained original packaging evidence")
    copied_source = str(Path(evidence["packaging"]["path"]).parent / inherited["receipt"])
    need(bound_json(root, {"path": copied_source, "sha256": inherited["sha256"]}) == original,
         "Retained original packaging receipt changed")
    need(packaging.get("stages") == [{"name": "finalize-appimage-digest", "exit_code": 0}],
         "Final AppImage metadata correction failed or was mislabeled as a full repack")
    original_rows, final_rows = original.get("assets"), packaging.get("assets")
    need(isinstance(original_rows, list) and len(original_rows) == 3 and isinstance(final_rows, list) and len(final_rows) == 3,
         "Packaging inventory is incomplete")
    initial = {row.get("channel"): row for row in original_rows}
    packed = {row.get("channel"): row for row in final_rows}
    keys = {item["receipt_key"] for item in CHANNELS.values()}
    need(set(initial) == set(packed) == keys, "Packaging channels differ")
    for channel, artifact in artifacts.items():
        key = CHANNELS[channel]["receipt_key"]
        need(packed[key] == {"channel": key, **artifact_identity(artifact)}
             and initial[key].get("name") == artifact["name"] and initial[key].get("bytes") == artifact["bytes"]
             and valid_sha(initial[key].get("sha256")), "Final packaged artifact identity differs")
        for value in (original, packaging):
            comparison = value.get("comparisons", {}).get(key, {})
            need(value.get("baselines", {}).get(key) == baseline(channel)
                 and comparison.get("changed_paths") == [CHANNELS[channel]["gui_path"]],
                 "Unexpected original baseline or package payload changes")
            if channel == "ubuntu22":
                need(comparison.get("control_change") == "Version only", "DEB control changes exceed version")
            if channel == "debian11":
                need(comparison.get("root_directory_renamed") is True, "Legacy root directory was not renamed")
        if channel != "appimage":
            need(initial[key] == packed[key] and original["comparisons"][key] == packaging["comparisons"][key],
                 "Digest correction changed an unrelated package")
    correction = packaging.get("appimage_digest_correction", {})
    old_comparison, new_comparison = original["comparisons"]["AppImage"], packaging["comparisons"]["AppImage"]
    need(correction.get("input_appimage_sha256") == initial["AppImage"]["sha256"]
         and correction.get("output_appimage_sha256") == artifacts["appimage"]["sha256"]
         and correction["input_appimage_sha256"] != correction["output_appimage_sha256"]
         and type(correction.get("offset")) is int and correction["offset"] > 0 and correction.get("bytes") == 16
         and correction.get("algorithm_source") == DIGEST_SOURCE
         and all(correction.get(key) is True for key in ("old_valid", "new_valid", "all_other_bytes_unchanged_from_input_candidate",
                                                        "runtime_code_unchanged_from_public_baseline")),
         "AppImage digest correction is incomplete or describes other archive bytes")
    for key in ("old_stored", "new_stored"):
        need(isinstance(correction.get(key), str) and re.fullmatch(r"[a-f0-9]{32}", correction[key]) is not None,
             "AppImage legacy digest value is malformed")
    need(correction["old_stored"] != correction["new_stored"]
         and old_comparison.get("runtime_prefix_unchanged") is True
         and correction.get("baseline_runtime_prefix_sha256") == correction.get("input_candidate_runtime_prefix_sha256")
         == old_comparison.get("runtime_prefix_sha256"), "AppImage original runtime identity differs")
    for key, other in (("baseline_runtime_prefix_sha256", "baseline_runtime_prefix_sha256"),
                       ("candidate_runtime_prefix_sha256", "final_runtime_prefix_sha256"),
                       ("normalized_runtime_prefix_sha256", "normalized_runtime_prefix_sha256")):
        need(valid_sha(correction.get(other)) and new_comparison.get(key) == correction[other],
             "AppImage corrected runtime prefix identity differs")
    need(new_comparison.get("runtime_prefix_bytes") == old_comparison.get("runtime_prefix_bytes")
         and new_comparison.get("runtime_prefix_changed_only_in_digest") is True
         and new_comparison.get("runtime_code_unchanged") is True,
         "AppImage runtime changed outside its legacy digest field")
    verify_serialized_packages(root, bound_json(root, evidence["serialized_packages"]), artifacts, build, packaging, evidence)


def verify_local(root):
    root = Path(root).resolve()
    manifest = json.loads(read_bounded(root, MANIFEST_PATH))
    need(manifest.get("schema") == "cath-linux-134-preview-v1" and manifest.get("repository") == REPOSITORY
         and manifest.get("version") == VERSION and manifest.get("tag") == TAG, "Unexpected Linux release identity")
    need(manifest.get("prerelease") is True and manifest.get("make_latest") is False
         and manifest.get("latest_stable_must_remain") == STABLE_TAG, "Preview/latest policy changed")
    qualification = manifest["qualification"]
    need(all(qualification.get(key) == "passed" for key in ("status", "build_review", "packaging_review", "upgrade_review")),
         "Build, archive or runtime qualification is pending")
    reviewer = qualification.get("reviewer")
    need(isinstance(reviewer, str) and reviewer.strip(), "Independent release reviewer is missing")
    need(manifest.get("source") == {"commit": SOURCE_COMMIT, "tree": SOURCE_TREE, "files": 615},
         "Built GUI source identity changed")
    rows = manifest.get("artifacts")
    need(isinstance(rows, list) and len(rows) == 3 and all(isinstance(row, dict) for row in rows),
         "Exactly three Linux packages are required")
    artifacts = {row.get("channel"): row for row in rows}
    need(set(artifacts) == set(CHANNELS), "Release channels are missing or duplicated")
    for channel, row in artifacts.items():
        name = CHANNELS[channel]["name"]
        need(row.get("name") == name and row.get("public_url") == "https://lajkto.eu/cath/downloads/" + name
             and type(row.get("bytes")) is int and 1024 < row["bytes"] <= 256 * 1024 * 1024
             and valid_sha(row.get("sha256")) and valid_sha(row.get("gui_sha256"))
             and row["sha256"] != CHANNELS[channel]["baseline_sha256"], "Candidate identity is pending or malformed")
    need(manifest.get("checksums_name") == SUMS_NAME, "Unexpected checksum asset")
    evidence = manifest["evidence"]
    original = bound_json(root, evidence["original_build"])
    build = bound_json(root, evidence["build"])
    packaging = bound_json(root, evidence["packaging"])
    need(original.get("schema") == "cath-linux-134-build-v1" and original.get("status") == "passed"
         and original.get("source_commit") == SOURCE_COMMIT and original.get("user_wallet_access") is False
         and original.get("native_rpc_built_or_executed") is False, "Original Linux build has not passed")
    verify_source_manifest(root, original, evidence["original_build"])
    successful_stages(root, original, {"source-clone", "source-checkout", "legacy-configure", "legacy-build", "legacy-tests",
                                "legacy-elf-version", "portable-configure", "portable-build", "portable-tests",
                                "portable-elf-version", "mock-configure", "mock-build", "mock-tests"},
                      Path(evidence["original_build"]["path"]).parent / "logs")
    need(build.get("schema") == "cath-linux-134-finalized-build-v1" and build.get("status") == "passed"
         and build.get("source_commit") == SOURCE_COMMIT
         and build.get("original_build_receipt_sha256") == evidence["original_build"]["sha256"]
         and build.get("source_changes") is False and build.get("native_rpc_changes") is False,
         "Finalized GUI build is missing or not bound to the original build")
    successful_stages(root, build, {"legacy-configure", "legacy-relink", "legacy-tests", "portable-configure", "portable-relink", "portable-tests"},
                      Path(evidence["build"]["path"]).parent / "logs")
    need(not any(key in value for value in (original, build, packaging) for key in ("error", "failure")),
         "Build/package evidence records a failure")
    need(set(build.get("profiles", {})) == {"legacy", "portable"}, "Both Linux profiles are required")
    for channel, artifact in artifacts.items():
        profile = build["profiles"][CHANNELS[channel]["profile"]]
        need(profile.get("sha256") == artifact["gui_sha256"] and profile.get("rpath_absent") is True
             and profile.get("legacy") is (channel == "debian11") and valid_sha(profile.get("cmake_cache_sha256")),
             "Package GUI does not match the finalized platform profile")
    verify_packaging(root, packaging, artifacts, build, evidence)
    need(set(evidence.get("channels", {})) == set(CHANNELS), "Runtime evidence must cover all three channels")
    for channel, artifact in artifacts.items():
        verify_runtime(root, channel, artifact, evidence["channels"][channel], reviewer)
    need(manifest.get("license") == {"path": "LICENSE", "asset_name": LICENSE_NAME, "sha256": LICENSE_SHA}
         and sha256(read_bounded(root, "LICENSE")) == LICENSE_SHA, "License identity changed")
    need(manifest.get("distribution") == {"mode": "linux_preview", "feed_changed_by_mirror_workflow": False,
         "windows_channel": "1.0.31", "android_channel": VERSION, "debian13_hold_retained": True},
         "Distribution boundary changed")
    current = json.loads(read_bounded(root, "wallet-releases/current.json"))
    need(current.get("tag") == STABLE_TAG and current.get("prerelease") is False, "Stable manifest was changed")
    notes = manifest["release_notes"]
    need(notes.get("path") == "Linux-1.0.34-Release-Notes.md" and notes.get("status") == "ready"
         and valid_sha(notes.get("sha256")), "Release notes are pending or unpinned")
    data = read_bounded(root, notes["path"])
    need(sha256(data) == notes["sha256"], "Reviewed release notes changed")
    text = data.decode("utf-8")
    need("PENDING" not in text and "DRAFT" not in text and SOURCE_COMMIT in text
         and all(row["sha256"] in text for row in artifacts.values()), "Notes omit exact identities or contain unresolved placeholders")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    args = parser.parse_args()
    manifest = verify_local(args.repo_root)
    print(json.dumps({"local_evidence_gate": "satisfied", "tag": TAG,
                      "artifacts": [artifact_identity(row) for row in manifest["artifacts"]],
                      "network_actions": False, "publication_performed": False}, indent=2))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print("BLOCKED:", str(error) if isinstance(error, GateError) else type(error).__name__, file=sys.stderr)
        raise SystemExit(1)
