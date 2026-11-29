"""Verify and stage separately signed releases of the CATH mainnet daemon."""

import base64
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tarfile
import tempfile
import time
from urllib.request import HTTPRedirectHandler, Request, build_opener
from zipfile import ZipFile

DOWNLOAD = "https://lajkto.eu/cath/downloads/"
FEED = DOWNLOAD + "cath-node-updates-v1.json"
GENESIS = "699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb"
PUBLIC_KEY = bytes.fromhex("302a300506032b65700321004216456cdaae7b61db6fbcd240b7cbca1effc9971c572603abe692dd98dd4002")
SHA256 = re.compile(r"[0-9a-f]{64}")
NAME = re.compile(r"CATH-Node-[0-9]+\.[0-9]+\.[0-9]+(?:-rc[0-9]+)?(?:-linux-x86_64\.tar\.gz|-Windows-x64\.zip)")
MAX_ARCHIVE = 160 * 1024 * 1024


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def get(url, timeout):
    return build_opener(NoRedirect()).open(Request(url, headers={"User-Agent": "CATH-Node-Updater/1"}), timeout=timeout)


def digest(path):
    checksum = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(256 * 1024), b""):
            checksum.update(chunk)
    return checksum.hexdigest()


def decode_json(raw):
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError("Duplicate release field")
            result[key] = value
        return result
    return json.loads(raw, object_pairs_hook=unique)


def verify(raw, clock=None):
    if len(raw) > 65536:
        raise ValueError("Oversize CATH node release feed")
    obj = decode_json(raw)
    if set(obj) != {"manifest", "signature"}:
        raise ValueError("Invalid signed release envelope")
    body = base64.b64decode(obj["manifest"], validate=True)
    signature = base64.b64decode(obj["signature"], validate=True)
    if len(body) > 40000 or len(signature) != 64:
        raise ValueError("Invalid signed release size")
    with tempfile.TemporaryDirectory(prefix="cath-node-verify-") as tmp:
        directory = Path(tmp)
        (directory / "manifest").write_bytes(body)
        (directory / "signature").write_bytes(signature)
        (directory / "public.der").write_bytes(PUBLIC_KEY)
        command = ["openssl", "pkeyutl", "-verify", "-pubin", "-keyform", "DER", "-inkey",
                   str(directory / "public.der"), "-rawin", "-in", str(directory / "manifest"),
                   "-sigfile", str(directory / "signature")]
        result = subprocess.run(command, capture_output=True, timeout=8)
        if result.returncode != 0:
            raise ValueError("Invalid CATH node publisher signature")

    manifest = decode_json(body)
    if (manifest.get("schema") != "cath-node-updates-v1" or manifest.get("genesis") != GENESIS
            or type(manifest.get("serial")) is not int or not 1 <= manifest["serial"] <= 1_000_000_000):
        raise ValueError("Wrong CATH release chain or sequence")
    published, expires = manifest.get("published"), manifest.get("expires")
    if (type(published) is not int or type(expires) is not int
            or not 0 < expires - published <= 30 * 86400):
        raise ValueError("Invalid CATH release validity interval")
    if clock is not None and not published - 300 <= clock < expires:
        raise ValueError("CATH node release is not currently valid")
    if not isinstance(manifest.get("assets"), dict):
        raise ValueError("Invalid CATH node asset mapping")
    return manifest


def target_for(manifest):
    if platform.machine().lower() not in ("x86_64", "amd64"):
        raise ValueError("The signed CATH node channel supports x86_64")
    variant = {"Linux": "linux-x86_64", "Windows": "windows-x64"}.get(platform.system())
    target = manifest["assets"].get(variant)
    suffix = {"linux-x86_64": "-linux-x86_64.tar.gz", "windows-x64": "-Windows-x64.zip"}.get(variant)
    if (not isinstance(target, dict) or not isinstance(target.get("filename"), str)
            or not NAME.fullmatch(target["filename"]) or not target["filename"].endswith(suffix)
            or type(target.get("bytes")) is not int or not 1 <= target["bytes"] <= MAX_ARCHIVE
            or not SHA256.fullmatch(target.get("sha256", ""))
            or not SHA256.fullmatch(target.get("binary_sha256", ""))
            or not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", target.get("version", ""))):
        raise ValueError("No valid release for the CATH node platform")
    return target


def download(target, dest):
    length = 0
    sha = hashlib.sha256()
    deadline = time.monotonic() + 100
    with get(DOWNLOAD + target["filename"], 15) as response, dest.open("xb") as stream:
        for data in iter(lambda: response.read(256 * 1024), b""):
            length += len(data)
            if length > target["bytes"] or time.monotonic() > deadline:
                raise ValueError("CATH node download exceeded signed bounds")
            sha.update(data)
            stream.write(data)
    if length != target["bytes"] or sha.hexdigest() != target["sha256"]:
        raise ValueError("CATH node archive digest mismatch")


def extract_daemon(target, source, destination):
    filename = "cathd.exe" if os.name == "nt" else "cathd"
    pattern = re.compile(r"CATH-Node-[0-9a-zA-Z.\-]+/bin/" + re.escape(filename) + "$")
    archive = ZipFile(source) if os.name == "nt" else tarfile.open(source, "r:gz")
    with archive:
        members = ([entry for entry in archive.infolist() if pattern.fullmatch(entry.filename)]
                   if os.name == "nt" else
                   [entry for entry in archive.getmembers() if pattern.fullmatch(entry.name) and entry.isfile()])
        if len(members) != 1:
            raise ValueError("Signed archive must contain exactly one CATH daemon")
        member = members[0]
        size = member.file_size if os.name == "nt" else member.size
        if not 0 < size <= 96 * 1024 * 1024:
            raise ValueError("CATH daemon archive entry is oversized")
        opened = archive.open(member) if os.name == "nt" else archive.extractfile(member)
        with opened as executable, destination.open("xb") as target_file:
            shutil.copyfileobj(executable, target_file, 256 * 1024)
    if digest(destination) != target["binary_sha256"]:
        raise ValueError("CATH daemon digest mismatch")
    if os.name != "nt":
        destination.chmod(0o700)


class NodeUpdates:
    def __init__(self, directory, environment):
        self.directory = directory
        self.environment = environment
        self.state = directory / "current.json"
        directory.mkdir(mode=0o700, parents=True, exist_ok=True)

    def current(self):
        try:
            obj = decode_json(self.state.read_bytes())
        except FileNotFoundError:
            return 0, None
        revision = obj["serial"]
        if (type(revision) is not int or not 1 <= revision <= 1_000_000_000
                or not SHA256.fullmatch(obj.get("binary_sha256", ""))):
            raise ValueError("Invalid local CATH node update state")
        path = self.path_for(revision)
        if digest(path) != obj["binary_sha256"]:
            raise ValueError("Previously verified CATH daemon was changed")
        return revision, path

    def path_for(self, revision):
        ext = ".exe" if os.name == "nt" else ""
        return self.directory / f"cathd-{revision}{ext}"

    def check(self, minimum):
        with get(FEED, 15) as response:
            manifest = verify(response.read(65537), int(time.time()))
        serial = manifest["serial"]
        if serial <= minimum:
            return None
        if manifest.get("compatible_with_existing_data") is not True:
            raise ValueError("Release requires operator review for existing node databases")
        target = target_for(manifest)
        final = self.path_for(serial)
        with tempfile.TemporaryDirectory(dir=self.directory, prefix="candidate-") as tmp:
            area = Path(tmp)
            download(target, area / "package")
            candidate = area / final.name
            extract_daemon(target, area / "package", candidate)
            version = subprocess.check_output([str(candidate), "--version"],
                                              env=self.environment, text=True, timeout=12)
            if f"CATH Native {target['version']} (mainnet)" not in version:
                raise ValueError("Downloaded daemon does not identify itself as expected")
            os.replace(candidate, final)
        return serial, final, target["binary_sha256"]

    def commit(self, serial, binary_sha256):
        with tempfile.NamedTemporaryFile(dir=self.directory, delete=False, mode="w", encoding="utf-8") as f:
            name = Path(f.name)
            try:
                json.dump({"serial": serial, "binary_sha256": binary_sha256}, f)
                f.flush()
                os.fsync(f.fileno())
            except BaseException:
                name.unlink(missing_ok=True)
                raise
        try:
            os.replace(name, self.state)
        finally:
            name.unlink(missing_ok=True)
