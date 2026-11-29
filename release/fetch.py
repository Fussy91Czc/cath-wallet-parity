#!/usr/bin/env python3
"""Fetch version-pinned CATH assets over HTTPS. Verify size and SHA-256 before installing."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
from urllib.parse import urlsplit
from urllib.request import urlopen

def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def download(asset, dest):
    path = dest / asset["name"]
    if path.is_file():
        if path.stat().st_size != asset["bytes"] or digest(path) != asset["sha256"]:
            raise ValueError(f"Existing file differs: {path}")
        return path
    if not asset.get("url"):
        raise ValueError(f"{asset['name']} is a local release candidate. Use the copy in release-assets/.")
    if urlsplit(asset["url"]).scheme != "https":
        raise ValueError("Expected an HTTPS asset URL")
    with tempfile.NamedTemporaryFile(dir=dest, delete=False) as f:
        temp = Path(f.name)
        try:
            with urlopen(asset["url"], timeout=40) as response:
                if urlsplit(response.geturl()).scheme != "https":
                    raise ValueError("Unexpected redirect")
                total = 0
                while chunk := response.read(1024 * 1024):
                    total += len(chunk)
                    if total > asset["bytes"]:
                        raise ValueError("Download exceeds release size")
                    f.write(chunk)
            f.flush()
            if total != asset["bytes"] or digest(temp) != asset["sha256"]:
                raise ValueError(f"Incomplete or changed download: {path.name}")
            try:
                os.link(temp, path)
            except FileExistsError:
                if digest(path) != asset["sha256"]:
                    raise
        finally:
            temp.unlink(missing_ok=True)
    return path


def main():
    rows = json.loads(Path(__file__).with_name("assets.json").read_text())
    assets = {row["id"]:row for row in rows}
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("asset", nargs="+", choices=sorted(assets) + ["all"])
    parser.add_argument("--dest", type=Path, default=Path("downloads"))
    args = parser.parse_args()
    args.dest.mkdir(parents=True, exist_ok=True)
    ids = [r["id"] for r in rows if r.get("url")] if "all" in args.asset else args.asset
    for key in dict.fromkeys(ids):
        print(download(assets[key], args.dest))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        sys.exit(str(error))
