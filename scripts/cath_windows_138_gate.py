#!/usr/bin/env python3
"""Verify exact Windows 1.0.38 preview evidence without network or execution."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import struct
import sys

from cath_android_135_gate import GateError, need, read_bounded, sha256, valid_sha

REPOSITORY = "Fussy91Czc/cath-wallet-parity"
VERSION = "1.0.38"
TAG = "cath-wallet-windows-v1.0.38-preview"
STABLE_TAG = "cath-wallet-v1.0.27"
SOURCE_COMMIT = "828306a7cc193355b2cfb600d783cfec934a98b9"
SOURCE_TREE = "6be7db60695f673d9f50066cac1476d85d90c62b"
REPOSITORY_TREE = "345b60db15b14f27040a6012ff080c7dd81ef918"
SOURCE_MANIFEST_SHA = "8db91e31933c632796eb1af527ed94932fd1f3be72df3214464102debf29592c"
RPC_SHA = "c83c2a2f1273ea4ea5e729dd3fa7fde9495a113afb7eda0073889c3cf15917d7"
GUI_SHA = "96fdbb5c85256616a7cd2fdaf46744d3e820be6fe83dcb49948540e24a14fb26"
ZIP_SHA = "5c24c4e3ab934a63705917aefc70647656771e6ed95517c12340f099abb6d8fa"
ZIP_BYTES = 123236914
BASELINE_SHA = "bea6af574d124b32a1a2f2fc05716170587554d154c588bd8a262eb23ada166c"
PATCH_SHA = "eb57edf74d27f343a3eb638ceb16aaff8e7cf335a7f3b0d49ef435bfdcf2e045"
QUALIFICATION_SHA = "636a0cdc78e01ccb750083261db5dbd9d1526d27e99d2ed5b9298bdf324271b9"
LICENSE_NAME = "CATH-Wallet-LICENSE.txt"
LICENSE_SHA = "b83af3a1c567ec82f50432281812897e7c6f982d4a0188cc6fbecd3e1441eb2b"
SUMS_NAME = "CATH-Wallet-1.0.38-Windows-SHA256SUMS.txt"
DIRECTORY = "wallet-releases/1.0.38"
QA_DIRECTORY = DIRECTORY + "/windows-qa"
MANIFEST_PATH = DIRECTORY + "/windows-preview-manifest.json"
REVIEWED_MANIFEST_SHA = "0dee107baa91e63046ce853ab6d3a3385a418ca99d9c712a35969e33ab218d07"
CHANNELS = {"windows": {"name": "CATH-Wallet-1.0.38-Windows-x64.zip"}}


def bound_json(root, reference):
    need(set(reference) == {"path", "sha256"} and valid_sha(reference["sha256"]), "Invalid evidence reference")
    data = read_bounded(root, reference["path"])
    need(sha256(data) == reference["sha256"], "Reviewed evidence identity changed")
    return json.loads(data)


def verify_local(root):
    root = Path(root).resolve()
    need(valid_sha(REVIEWED_MANIFEST_SHA), "Final Windows review and immutable manifest pin are incomplete")
    raw = read_bounded(root, MANIFEST_PATH)
    need(sha256(raw) == REVIEWED_MANIFEST_SHA, "Reviewed Windows manifest identity changed")
    manifest = json.loads(raw)
    need(manifest["schema"] == "cath-windows-138-preview-v1" and manifest["repository"] == REPOSITORY
         and manifest["version"] == VERSION and manifest["tag"] == TAG, "Unexpected Windows release identity")
    need(manifest["prerelease"] is True and manifest["make_latest"] is False
         and manifest["latest_stable_must_remain"] == STABLE_TAG, "Preview/latest policy changed")
    need(manifest["source"] == {"commit": SOURCE_COMMIT, "tree": SOURCE_TREE, "files": 625}, "Built source identity changed")
    qualification = manifest["qualification"]
    need(all(qualification[k] == "passed" for k in ("status", "build_review", "packaging_review", "component_review",
         "isolated_gui_layout_review", "offline_rpc_upgrade_review", "visual_review", "security_scan_review")),
         "A Windows preview qualification remains incomplete")
    need(qualification["normal_gui_upgrade"] == "not_tested" and qualification["browser_shell_launch"] == "not_tested"
         and isinstance(qualification["reviewer"], str) and qualification["reviewer"].strip(), "Qualification scope changed")
    need(manifest["artifacts"] == [{"channel": "windows", "name": CHANNELS["windows"]["name"], "bytes": ZIP_BYTES,
         "sha256": ZIP_SHA, "gui_sha256": GUI_SHA, "native_rpc_sha256": RPC_SHA,
         "public_url": "https://lajkto.eu/cath/downloads/" + CHANNELS["windows"]["name"]}], "Exact ZIP identity changed")
    need(manifest["checksums_name"] == SUMS_NAME, "Unexpected checksum asset")
    refs = manifest["evidence"]
    names = {"qualification": "windows-138-qualification.json", "gui_build": "gui-build-receipt.json",
             "native_build": "native-build-receipt.json", "packaging": "windows-package.json",
             "security": "windows-security-scan.json", "layout": "layout-smoke-receipt.json",
             "rpc_upgrade": "rpc-upgrade-receipt.json", "components": "component-test-summary.json",
             "source_manifest": "source-manifest.json"}
    need(set(refs) == set(names) and all(refs[k]["path"] == QA_DIRECTORY + "/" + n for k, n in names.items()),
         "Required Windows evidence is missing or redirected")
    evidence = {k: bound_json(root, ref) for k, ref in refs.items()}
    q, gui, native, package, security, layout, rpc, components, source = (evidence[k] for k in names)
    need(refs["qualification"]["sha256"] == QUALIFICATION_SHA and refs["source_manifest"]["sha256"] == SOURCE_MANIFEST_SHA,
         "Reviewed qualification or source manifest differs")
    need(q["schema"] == "cath-windows-138-qualification-v1" and q["version"] == VERSION
         and q["platform"] == "windows-x64" and q["channel"] == "preview"
         and q["status"] == "qualified_for_public_preview_with_documented_limits"
         and q["source_commit"] == SOURCE_COMMIT and q["source_tree"] == REPOSITORY_TREE
         and q["source_before_after_identical"] is True and q["source_files"] == 625
         and q["native_patch_sha256"] == PATCH_SHA, "Consolidated qualification differs")
    for name, metadata in q["evidence"].items():
        data = read_bounded(root, QA_DIRECTORY + "/" + name)
        need(len(data) == metadata["bytes"] and sha256(data) == metadata["sha256"], "Original qualification evidence bytes changed")
    verify_builds(root, q, gui, native, components, source)
    verify_package(q, package)
    verify_runtime(root, q, package, security, layout, rpc)
    verify_public_distribution(root, manifest, source)
    need(manifest["license"] == {"path": "LICENSE", "asset_name": LICENSE_NAME, "sha256": LICENSE_SHA}
         and sha256(read_bounded(root, "LICENSE")) == LICENSE_SHA, "License changed")
    need(manifest["distribution"] == {"mode": "windows_preview", "feed_changed_by_mirror_workflow": False,
         "public_archive_verified_before_github_mutation": True}, "Mirror distribution scope changed")
    notes = manifest["release_notes"]
    need(notes["path"] == "Windows-1.0.38-Release-Notes.md" and notes["status"] == "ready", "Windows notes are not ready")
    body = read_bounded(root, notes["path"])
    need(sha256(body) == notes["sha256"], "Reviewed Windows notes changed")
    text = body.decode("utf-8")
    need("PENDING" not in text and "DRAFT" not in text and SOURCE_COMMIT in text and ZIP_SHA in text
         and "Mark-of-the-Web" in text and "not tested" in text and "no Authenticode signature" in text,
         "Release notes omit exact identity or current preview limitations")
    return manifest


def verify_public_distribution(root, manifest, source):
    ref = manifest["official_publication"]
    need(ref == {"path": DIRECTORY + "/windows-publication-receipt.json",
         "sha256": "de068ce88463f89f71fc6c9770a3c15e3d35e5eba741e2520b08f06b56170349"},
         "Official publication evidence identity changed")
    publication = bound_json(root, ref)
    need(publication["schema"] == "cath-windows-138-publication-v1" and publication["published"] is True
         and publication["version"] == VERSION and publication["source_commit"] == SOURCE_COMMIT
         and publication["live_sha256_verified"] is True and publication["qualification_sha256"] == QUALIFICATION_SHA
         and publication["authenticode"] == "NotSigned" and publication["browser_smart_screen_path_retested"] is False,
         "Official publication result or qualification scope differs")
    notes = read_bounded(root, manifest["release_notes"]["path"])
    sums = (ZIP_SHA + "  " + CHANNELS["windows"]["name"] + "\n").encode("ascii")
    expected = {CHANNELS["windows"]["name"]: (ZIP_BYTES, ZIP_SHA), SUMS_NAME: (len(sums), sha256(sums)),
                manifest["release_notes"]["path"]: (len(notes), sha256(notes))}
    rows = publication["artifacts"]
    need(len(rows) == 3 and {row["name"] for row in rows} == set(expected), "Official download evidence inventory differs")
    for row in rows:
        need((row["bytes"], row["sha256"]) == expected[row["name"]] and row["http_status"] == 200
             and row["full_download_verified"] is True
             and row["public_url"] == "https://lajkto.eu/cath/downloads/" + row["name"],
             "Official HTTP response or complete downloaded bytes differ")
    need(publication["artifact"] == next(row for row in rows if row["name"] == CHANNELS["windows"]["name"])
         and publication["protected_before"] == publication["protected_after"], "Publication artifact or protected-file check differs")
    ref = manifest["shipping_feed"]
    need(ref == {"path": DIRECTORY + "/windows-shipping-feed-verification.json",
         "sha256": "4a33f10c2560ef5704e93500c3507f002f469d9635ae5375982d33ae74d4b1e5"}, "Live shipping feed evidence changed")
    feed = bound_json(root, ref)
    source_files = {f["path"]: f["sha256"] for f in source["files"]}
    need(feed["passed"] is True and feed["same_shipping_parser"] is True and feed["source_commit"] == SOURCE_COMMIT
         and feed["header_sha256"] == source_files["wallet/android/walletrelease.h"]
         and set(feed["channels"]) == {"cs", "en", "de"}, "Live shipping selector qualification is incomplete")
    for language in feed["channels"].values():
        need(language["http_status"] == 200 and language["exit"] == 0
             and language["result"]["Windows"] == {"path": "/cath/downloads/" + CHANNELS["windows"]["name"], "version": VERSION}
             and language["result"]["Debian13"] == {"path": "", "version": None}
             and language["result"]["Unsupported"] == {"path": "", "version": None},
             "Live Windows updater selected a different package or changed a held/unsupported channel")


def verify_builds(root, q, gui, native, components, source):
    need(gui["source_commit"] == SOURCE_COMMIT and gui["source_tree"] == REPOSITORY_TREE
         and gui["source_files"] == 625 and gui["source_manifest_sha256"] == SOURCE_MANIFEST_SHA
         and gui["source_before_after_identical"] is True and gui["gui_sha256"] == GUI_SHA
         and gui["production_pq_height"] == 4657 and gui["staking_height"] == 10000 and gui["lab_flags"] is False,
         "GUI build source, flags or artifact differs")
    stages = {s["name"]: s for s in gui["steps"]}
    expected_stages = {"configure", "build", "targeted-tests", "ui-test-extended-budget"} | {
        suite + "-" + step for suite in ("pq_status_badge_mock", "overview_mock", "public_migration_mock")
        for step in ("configure", "build", "tests")}
    need(len(stages) == len(gui["steps"]) and set(stages) == expected_stages, "GUI build/test stage inventory differs")
    need(all(type(s["exit_code"]) is int and s["exit_code"] == (8 if n == "targeted-tests" else 0)
             and valid_sha(s["log_sha256"]) for n, s in stages.items()), "Unexpected build/test execution result")
    need(q["component_qualification"] == {"initial_suites_passed": 5, "initial_ui_budget_seconds": 20,
         "initial_ui_timeout": True, "same_ui_binary_rerun_exit_code": 0, "rerun_seconds": 7.41,
         "rerun_budget_seconds": 180, "additional_suites_passed": 4, "total_suites_passed_ultimately": 10,
         "source_or_ctest_requirement_changed": False, "qtest_assertion_count_claimed": False}, "Test timeout/rerun disclosure changed")
    need({c["suite"]: (c["ctest_passed"], c["ctest_failed"]) for c in components} == {
         "pq_status_badge_mock": (1, 0), "overview_mock": (1, 0), "public_migration_mock": (2, 0)},
         "Focused test suite results differ")
    need(source["source_commit"] == SOURCE_COMMIT and source["source_tree"] == REPOSITORY_TREE
         and len(source["files"]) == 625 and len({f["path"] for f in source["files"]}) == 625,
         "Source manifest inventory differs")
    for f in source["files"]:
        need(f["path"].startswith("wallet/android/") and valid_sha(f["sha256"]), "Invalid source manifest file")
    need(native["native_base_commit"] == "8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03"
         and native["rpc_sha256"] == RPC_SHA and native["rpc_bytes"] == 24783953
         and native["network"] == "mainnet" and native["production_pq_height"] == 4657
         and native["staking_height"] == 10000 and native["rehearsal"] is False
         and [s["name"] for s in native["steps"]] == ["configure", "build", "version"]
         and all(type(s["exit_code"]) is int and s["exit_code"] == 0 for s in native["steps"]), "Native whole-plan RPC build differs")
    need(sha256(read_bounded(root, "qa/native/cath-pq-plan-step-137.patch")) == PATCH_SHA, "Native whole-plan patch changed")


def verify_package(q, package):
    p = package["package"]
    need(package["schema"] == "cath-windows-138-package-v1" and package["source_commit"] == SOURCE_COMMIT
         and package["source_tree"] == REPOSITORY_TREE and package["baseline_sha256"] == BASELINE_SHA
         and p == q["package"] and p["name"] == CHANNELS["windows"]["name"]
         and p["sha256"] == ZIP_SHA and p["bytes"] == ZIP_BYTES
         and p["gui_sha256"] == GUI_SHA and p["native_rpc_sha256"] == RPC_SHA
         and p["entries"] == 1757 and p["baseline_entries"] == 1756
         and p["changed_paths"] == ["CATH-Wallet/cath-wallet-rpc.exe", "CATH-Wallet/cath-wallet.exe", "CATH-Wallet/PATCHLOG.md"]
         and p["added_paths"] == ["CATH-Wallet/README.md"] and p["preserved_notice_files"] == 178
         and p["other_payloads_identical"] is True, "Serialized package or baseline identity differs")
    versions = package["packaged_versions"]
    need(versions["cath-wallet.exe"] == {"exit_code": 0, "version": "CATH Wallet 1.0.38", "sha256": GUI_SHA}
         and versions["cath-wallet-rpc.exe"] == {"exit_code": 0, "version": "CATH Native 1.2.0 (mainnet)", "sha256": RPC_SHA},
         "Actual packaged executable version checks differ")


def verify_runtime(root, q, package, security, layout, rpc):
    hashes = {"cath-wallet.exe": GUI_SHA, "cath-wallet-rpc.exe": RPC_SHA}
    need(type(security["scan_exit"]) is int and security["scan_exit"] == 0 and security["detections"] == []
         and security["protections_changed"] is False and security["files_before"] == hashes and security["files_after"] == hashes
         and security["authenticode"] == [{"name": "cath-wallet.exe", "status": "NotSigned"},
                                         {"name": "cath-wallet-rpc.exe", "status": "NotSigned"}], "Security scan scope or binary identity differs")
    for phase in ("before", "after"):
        need(security[phase] == {"AntivirusEnabled": True, "RealTimeProtectionEnabled": True,
             "AMServiceEnabled": True, "AntivirusSignatureVersion": "1.465.30.0"}, "Windows protection state changed")
    need(layout["qpa_platform"] == "offscreen" and layout["quick_backend"] == "software"
         and layout["data_and_registry_distinct_from_normal_mode"] is True and layout["qa_registry_unchanged"] is True
         and layout["no_qa_wallet_data_created"] is True and layout["mining_or_node_auto_started"] is False
         and layout["results"]["new"]["exit_code"] == 0 and layout["results"]["new"]["version"] == VERSION,
         "Actual final GUI layout run failed or scope changed")
    actual = q["actual_package_gui"]
    need(actual["exit_code"] == 0 and actual["package_runtime_only"] is True and actual["normal_wallet_access"] is False
         and actual["three_screenshots_generated"] is True and len(actual["visual_review"]) == 2,
         "Final packaged GUI/visual review is incomplete")
    for case in ("open", "node"):
        data = read_bounded(root, QA_DIRECTORY + "/layout-new-" + case + ".png")
        info = layout["results"]["new"]["images"][case]
        need(len(data) == info["bytes"] and sha256(data) == info["sha256"] and data.startswith(b"\x89PNG\r\n\x1a\n")
             and struct.unpack(">II", data[16:24]) == (1100, 780), "Reviewed original screenshot differs")
    need(rpc == q["offline_rpc_upgrade"] and rpc["new_zip_sha256"] == ZIP_SHA and rpc["old_zip_sha256"] == BASELINE_SHA
         and rpc["rpc_sha256"] == RPC_SHA and all(rpc[k] is True for k in ("same_key_file_sha256", "same_key_file_identity",
         "same_address", "same_contact", "zero_balance_before_after", "rpc_bound_loopback", "offline_flag",
         "whole_plan_rpc_route_present", "closed_wallet_plan_request_rejected"))
         and rpc["transactions_signed_or_sent"] is False and rpc["gui_upgrade_tested"] is False,
         "Offline synthetic-wallet compatibility check failed or overclaims GUI qualification")
    need(len(q["limitations"]) >= 5 and q["security_scan"]["authenticode"] == "NotSigned"
         and package["normal_gui_upgrade_qualified"] is False, "Required preview limitations are missing")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    verify_local(parser.parse_args().repo_root)
    print(json.dumps({"local_evidence_gate": "satisfied", "tag": TAG, "artifact_sha256": ZIP_SHA,
                      "network_actions": False, "publication_performed": False}))


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print("BLOCKED:", str(error) if isinstance(error, GateError) else type(error).__name__, file=sys.stderr)
        raise SystemExit(1)
