#!/usr/bin/env python3
"""Verify source files without building or running the application."""

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="checkout or incremental tree root")
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--delta-only", action="store_true")
    args = parser.parse_args()
    manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
    root = args.root.resolve()
    files = manifest["files"]
    seen = set()
    checked = 0
    for entry in files:
        name = entry["path"]
        relative = PurePosixPath(name)
        if relative.is_absolute() or ".." in relative.parts or name in seen:
            raise SystemExit(f"Invalid or duplicate manifest path: {name}")
        if not name.startswith("wallet/android/"):
            raise SystemExit(f"Unexpected source subtree: {name}")
        seen.add(name)
        if args.delta_only and entry["existing_main_blob"]:
            continue
        path = root.joinpath(*relative.parts)
        if path.is_symlink() or not path.is_file() or not path.resolve().is_relative_to(root):
            raise SystemExit(f"Missing, symlinked or escaping source: {name}")
        data = path.read_bytes()
        blob = hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest()
        if len(data) != entry["bytes"] or hashlib.sha256(data).hexdigest() != entry["sha256"]:
            raise SystemExit(f"Source digest mismatch: {name}")
        if blob != entry["git_blob_sha1"]:
            raise SystemExit(f"Git blob mismatch: {name}")
        checked += 1
    expected = manifest["changed_or_added_files"] if args.delta_only else manifest["snapshot_files"]
    if checked != expected:
        raise SystemExit("Manifest file count mismatch")
    print(json.dumps({"verified_files": checked, "delta_only": args.delta_only}))


if __name__ == "__main__":
    main()
