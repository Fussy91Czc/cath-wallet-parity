#!/usr/bin/env python3
"""Create a fresh package set correcting only the AppImage's legacy MD5 field.

Original candidates and public baselines remain immutable. This reads package
bytes, never launches their payloads, and requires the original .33 digest to
validate using the pinned upstream appimagetool algorithm before writing .34.
Run verify_packages_134.py on the resulting directory before runtime QA.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil

from verify_packages_134 import (APPIMAGE_DIGEST_SOURCE, BASELINES, SOURCE_COMMIT,
                                 digest_file, image_offset, legacy_type2_md5,
                                 need, normalized_prefix, now)


def copy_exclusive(source, target):
    with source.open("rb") as src, target.open("xb") as dst:
        shutil.copyfileobj(src, dst)
    target.chmod(source.stat().st_mode & 0o7777)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True)
    parser.add_argument("--package-dir", type=Path, default=Path("packaging-final"))
    parser.add_argument("--output-dir", type=Path, default=Path("packaging-digestfix"))
    args = parser.parse_args()
    stage = args.stage.resolve(strict=True)
    source = (stage / args.package_dir).resolve(strict=True)
    target = (stage / args.output_dir).resolve()
    source.relative_to(stage)
    target.relative_to(stage)
    need(target != source and not target.exists(), "Output package directory must be new")
    original_bytes = (source / "package-receipt.json").read_bytes()
    receipt = json.loads(original_bytes)
    need(receipt["status"] == "passed" and receipt["source_commit"] == SOURCE_COMMIT, "Unqualified input package set")
    input_assets = {x["channel"]: dict(x) for x in receipt["assets"]}
    need(len(input_assets) == len(receipt["assets"]) == 3 and set(input_assets) == set(BASELINES), "Unexpected input package channels")
    target.mkdir()
    (target / "baselines").mkdir()
    (target / "artifacts").mkdir()
    (target / "source-package-receipt.json").write_bytes(original_bytes)
    receipt["status"] = "running"
    receipt["inherited_packaging_evidence"] = {
        "receipt": "source-package-receipt.json", "sha256": hashlib.sha256(original_bytes).hexdigest(),
        "stages_rerun": False, "input_candidates_retained_unchanged": True}
    receipt["stages"] = []

    def save():
        (target / "package-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")

    save()
    try:
        for channel, (name, size, digest) in BASELINES.items():
            old = source / "baselines" / name
            need(old.stat().st_size == size and digest_file(old) == digest, "Public baseline drift")
            copy_exclusive(old, target / "baselines" / name)
            meta = input_assets[channel]
            need(meta["name"] == name.replace("1.0.33", "1.0.34"), "Unexpected candidate filename")
            candidate = source / "artifacts" / meta["name"]
            need(candidate.stat().st_size == meta["bytes"] and digest_file(candidate) == meta["sha256"], "Input candidate drift")
            copy_exclusive(candidate, target / "artifacts" / meta["name"])
        old_image = target / "baselines" / BASELINES["AppImage"][0]
        new_image = target / "artifacts" / input_assets["AppImage"]["name"]
        old_offset, old_prefix, old_elf_end, old_meta = image_offset(old_image)
        new_offset, copied_prefix, new_elf_end, new_meta = image_offset(new_image)
        need(old_offset == new_offset and old_elf_end == new_elf_end, "Runtime layout differs")
        old_digest = legacy_type2_md5(old_image, old_meta)
        need(old_digest == old_meta[".digest_md5"]["stored_hex"], "Original .33 digest does not validate")
        corrected_digest = legacy_type2_md5(new_image, new_meta)
        need(corrected_digest != new_meta[".digest_md5"]["stored_hex"], "Input candidate digest is already correct")
        old_normalized = normalized_prefix(old_image, old_offset, old_meta)
        need(old_normalized == normalized_prefix(new_image, new_offset, new_meta), "Runtime prefix differs outside digest")
        digest_offset = new_meta[".digest_md5"]["offset"]
        original_candidate_bytes = new_image.read_bytes()
        with new_image.open("r+b") as output:
            output.seek(digest_offset)
            need(output.write(bytes.fromhex(corrected_digest)) == 16, "Partial digest write")
            output.flush()
            os.fsync(output.fileno())
        final_bytes = new_image.read_bytes()
        need(final_bytes[:digest_offset] == original_candidate_bytes[:digest_offset] and
             final_bytes[digest_offset + 16:] == original_candidate_bytes[digest_offset + 16:],
             "Unexpected bytes changed during metadata correction")
        final_offset, final_prefix, _, final_meta = image_offset(new_image)
        need(legacy_type2_md5(new_image, final_meta) == final_meta[".digest_md5"]["stored_hex"] == corrected_digest,
             "Corrected AppImage digest does not validate")
        need(normalized_prefix(new_image, final_offset, final_meta) == old_normalized, "Runtime code drift")
        correction = {"input_appimage_sha256": input_assets["AppImage"]["sha256"],
                      "output_appimage_sha256": digest_file(new_image), "offset": digest_offset, "bytes": 16,
                      "old_stored": old_digest, "new_stored": corrected_digest,
                      "old_valid": True, "new_valid": True, "algorithm_source": APPIMAGE_DIGEST_SOURCE,
                      "all_other_bytes_unchanged_from_input_candidate": True,
                      "runtime_code_unchanged_from_public_baseline": True,
                      "baseline_runtime_prefix_sha256": old_prefix,
                      "input_candidate_runtime_prefix_sha256": copied_prefix,
                      "final_runtime_prefix_sha256": final_prefix,
                      "normalized_runtime_prefix_sha256": hashlib.sha256(old_normalized).hexdigest(),
                      "completed_utc": now()}
        receipt["appimage_digest_correction"] = correction
        app_comparison = receipt["comparisons"]["AppImage"]
        app_comparison.pop("runtime_prefix_unchanged", None)
        app_comparison.pop("runtime_prefix_sha256", None)
        app_comparison.update(runtime_prefix_changed_only_in_digest=True, runtime_code_unchanged=True,
                              baseline_runtime_prefix_sha256=old_prefix, candidate_runtime_prefix_sha256=final_prefix,
                              normalized_runtime_prefix_sha256=correction["normalized_runtime_prefix_sha256"])
        receipt["stages"] = [{"name": "finalize-appimage-digest", "exit_code": 0}]
        receipt["assets"] = []
        for channel in BASELINES:
            path = target / "artifacts" / input_assets[channel]["name"]
            receipt["assets"].append({"channel": channel, "name": path.name,
                                      "bytes": path.stat().st_size, "sha256": digest_file(path)})
        sums = "".join(x["sha256"] + "  " + x["name"] + "\n" for x in receipt["assets"])
        (target / "artifacts/CATH-Wallet-1.0.34-Linux-SHA256SUMS.txt").write_text(sums)
        receipt["status"] = "passed"
    except Exception as error:
        receipt["status"] = "failed"
        receipt["error"] = type(error).__name__ + ": " + str(error)
        raise
    finally:
        save()
    print(json.dumps({"package_directory": str(target), "assets": receipt["assets"],
                      "appimage_digest_correction": receipt["appimage_digest_correction"]}, indent=2))


if __name__ == "__main__":
    main()
