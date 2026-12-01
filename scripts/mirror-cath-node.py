#!/usr/bin/env python3
"""Mirror already signed CATH binaries without creating or using a release key."""
import argparse
import base64
import hashlib
import json
import re
import subprocess
import tarfile
import tempfile
import time
import urllib.request
from urllib.parse import urlsplit
import zipfile
from pathlib import Path

KEY = bytes.fromhex("302a300506032b65700321004216456cdaae7b61db6fbcd240b7cbca1effc9971c572603abe692dd98dd4002")
GENESIS = "699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb"
SOURCE = "https://lajkto.eu/cath/downloads/"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


class SameOriginRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, request, fp, code, message, headers, newurl):
        target = urlsplit(newurl)
        require(target.scheme == "https" and target.hostname == "lajkto.eu" and
                target.port in (None, 443) and not target.username and not target.password and
                re.fullmatch(r"/cath/downloads/[A-Za-z0-9][A-Za-z0-9._-]*", target.path) and
                not target.query and not target.fragment,
                "Refusing unexpected download redirect")
        return super().redirect_request(request, fp, code, message, headers, newurl)


def verified_manifest(path):
    raw = path.read_bytes()
    require(len(raw) <= 131072, "Manifest envelope too large")
    envelope = json.loads(raw)
    payload = base64.b64decode(envelope["manifest"], validate=True)
    signature = base64.b64decode(envelope["signature"], validate=True)
    require(len(signature) == 64, "Invalid signature length")
    with tempfile.TemporaryDirectory() as work:
        folder = Path(work)
        (folder / "key.der").write_bytes(KEY)
        (folder / "manifest").write_bytes(payload)
        (folder / "signature").write_bytes(signature)
        subprocess.run(["openssl", "pkeyutl", "-verify", "-pubin", "-keyform", "DER", "-inkey",
                        str(folder / "key.der"), "-rawin", "-in", str(folder / "manifest"),
                        "-sigfile", str(folder / "signature")], check=True, capture_output=True)
    manifest = json.loads(payload)
    now = int(time.time())
    require(manifest.get("schema") == "cath-node-updates-v1", "Wrong schema")
    require(manifest.get("genesis") == GENESIS, "Wrong mainnet genesis")
    require(type(manifest.get("serial")) is int and manifest["serial"] >= 2, "Invalid serial")
    require(type(manifest.get("published")) is int and type(manifest.get("expires")) is int,
            "Invalid publication timestamps")
    require(manifest["published"] <= now + 300 < manifest["expires"], "Manifest expired or not yet valid")
    require(manifest.get("compatible_with_existing_data") is True, "Unsupported data migration")
    require(set(manifest["assets"]) == {"linux-x86_64", "windows-x64"}, "Unexpected platform list")
    return raw, manifest


def fetch_asset(asset, destination, cached):
    filename = asset["filename"]
    expected = asset["sha256"]
    count = asset["bytes"]
    require(type(count) is int and 0 < count <= 256 * 1024 * 1024, "Invalid asset size")
    require(re.fullmatch(r"[0-9a-f]{64}", expected), "Invalid archive digest")
    require(re.fullmatch(r"[0-9a-f]{64}", asset["binary_sha256"]), "Invalid binary digest")
    target = destination / filename
    if cached:
        source = (cached / filename).open("rb")
    else:
        source = urllib.request.build_opener(SameOriginRedirect()).open(SOURCE + filename, timeout=90)
        require(source.status == 200 and source.url.startswith(SOURCE), "Unexpected download destination")
    total = 0
    with source, target.open("xb") as output:
        while chunk := source.read(1024 * 1024):
            total += len(chunk)
            require(total <= count, "Oversized archive")
            output.write(chunk)
    require(total == count and digest(target) == expected, "Archive size or hash mismatch")
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, default=Path("node-updates/cath-node-updates-v1.json"))
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--cached", type=Path, help="Use local original archives for repeatable verification")
    args = parser.parse_args()
    raw, manifest = verified_manifest(args.manifest)
    versions = {entry["version"] for entry in manifest["assets"].values()}
    require(len(versions) == 1, "Mixed release versions")
    version = versions.pop()
    require(re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version), "Invalid release version")
    args.output.mkdir(parents=True, exist_ok=False)
    for platform, asset in manifest["assets"].items():
        expected_name = f"CATH-Node-{version}-" + ("Windows-x64.zip" if platform == "windows-x64" else "linux-x86_64.tar.gz")
        require(asset["filename"] == expected_name, "Unexpected archive name")
        archive = fetch_asset(asset, args.output, args.cached)
        if platform == "windows-x64":
            with zipfile.ZipFile(archive) as package:
                member = package.getinfo(f"CATH-Node-{version}-Windows-x64/bin/cathd.exe")
                require(0 < member.file_size <= 128 * 1024 * 1024 and not member.is_dir(), "Invalid Windows binary")
                binary = package.read(member)
            filename = "cathd-windows-x64.exe"
        else:
            with tarfile.open(archive, "r:gz") as package:
                member = package.getmember(f"CATH-Node-{version}/bin/cathd")
                require(member.isfile() and 0 < member.size <= 128 * 1024 * 1024, "Invalid Linux binary")
                binary = package.extractfile(member).read()
            filename = "cathd-linux-x86_64"
        require(hashlib.sha256(binary).hexdigest() == asset["binary_sha256"], "Daemon hash mismatch")
        (args.output / filename).write_bytes(binary)
    (args.output / "cath-node-updates-v1.json").write_bytes(raw)
    sums = "".join(f"{digest(p)}  {p.name}\n" for p in sorted(args.output.iterdir()))
    (args.output / "SHA256SUMS.txt").write_text(sums)
    immutable = [entry["filename"] for entry in manifest["assets"].values()] + ["cathd-linux-x86_64", "cathd-windows-x64.exe"]
    print(json.dumps({"version": version, "tag": "cath-node-v" + version, "immutable_files": immutable,
                      "serial": manifest["serial"], "files": [p.name for p in sorted(args.output.iterdir())]}))


if __name__ == "__main__":
    main()
