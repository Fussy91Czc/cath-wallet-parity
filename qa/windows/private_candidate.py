"""One-run encrypted delivery of the exact unpublished Windows 1.0.33 ZIP.

Uses pyca/cryptography AESGCM and RSA-OAEP. No custom cryptographic primitive.
Only public.pem and recipient.json may leave the receiving runner.
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import struct
import sys
import time
import urllib.error
import urllib.request

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding, rsa
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

REPOSITORY = "Fussy91Czc/cath-wallet-parity"
PACKAGE = "CATH-Wallet-1.0.33-Windows-x64.zip"
SIZE = 119607585
SHA256 = "89bdcdcf3007f2abe8e25f21eec205c4d274429f6e5834ebf02c114f7739be40"
MAGIC = b"CATHQA1\n"
LABEL = b"CATH-Windows-QA-Envelope-v1"


def fail(message: str) -> None:
    raise RuntimeError(message)


def digest(path: Path) -> str:
    with path.open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def canonical(value: dict) -> bytes:
    return json.dumps(value, sort_keys=True, separators=(",", ":")).encode("ascii")


def fingerprint(key) -> str:
    der = key.public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo)
    return hashlib.sha256(der).hexdigest()


def oaep():
    return padding.OAEP(mgf=padding.MGF1(hashes.SHA256()), algorithm=hashes.SHA256(), label=LABEL)


def metadata(root: Path) -> dict:
    value = json.loads((root / "public" / "recipient.json").read_text(encoding="utf-8"))
    expected = {"format", "repository", "run_id", "attempt", "commit", "source_reference", "package", "size", "sha256", "public_key_sha256"}
    if set(value) != expected or value["format"] != "CATH-Windows-QA-Envelope-v1":
        fail("Unexpected recipient metadata")
    if value["repository"] != REPOSITORY or value["package"] != PACKAGE or value["size"] != SIZE or value["sha256"] != SHA256:
        fail("Candidate identity mismatch")
    if not re.fullmatch(r"[1-9][0-9]{0,20}", str(value["run_id"])) or not re.fullmatch(r"[1-9][0-9]{0,5}", str(value["attempt"])):
        fail("Invalid run identity")
    if not re.fullmatch(r"[a-f0-9]{40}", value["commit"]) or not re.fullmatch(r"[a-f0-9]{40}", value["source_reference"]) or not re.fullmatch(r"[a-f0-9]{64}", value["public_key_sha256"]):
        fail("Invalid source/key identity")
    return value


def write_exclusive(path: Path, payload: bytes, mode: int = 0o600) -> None:
    fd = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, mode)
    with os.fdopen(fd, "wb") as handle:
        handle.write(payload)


def generate(root: Path, run_id: str, attempt: str, commit: str, source_reference: str) -> None:
    root.mkdir(parents=True, exist_ok=False)
    (root / "public").mkdir()
    (root / "results").mkdir()
    key = rsa.generate_private_key(public_exponent=65537, key_size=3072)
    public = key.public_key()
    value = {"format": "CATH-Windows-QA-Envelope-v1", "repository": REPOSITORY,
             "run_id": run_id, "attempt": attempt, "commit": commit, "source_reference": source_reference,
             "package": PACKAGE, "size": SIZE, "sha256": SHA256,
             "public_key_sha256": fingerprint(public)}
    write_exclusive(root / "private.pem", key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    write_exclusive(root / "public" / "public.pem", public.public_bytes(serialization.Encoding.PEM, serialization.PublicFormat.SubjectPublicKeyInfo), 0o644)
    write_exclusive(root / "public" / "recipient.json", canonical(value) + b"\n", 0o644)
    metadata(root)
    print(json.dumps({"public_key_sha256": value["public_key_sha256"], "run_id": run_id, "attempt": attempt, "commit": commit}), flush=True)
    print((root / "public" / "public.pem").read_text(encoding="ascii"), flush=True)


def pack(payload: bytes, value: dict, public) -> bytes:
    key = AESGCM.generate_key(bit_length=256)
    nonce = secrets.token_bytes(12)
    header = {"recipient": value, "nonce": base64.b64encode(nonce).decode("ascii"),
              "wrapped_key": base64.b64encode(public.encrypt(key, oaep())).decode("ascii")}
    aad = canonical(header)
    ciphertext = AESGCM(key).encrypt(nonce, payload, aad)
    return MAGIC + struct.pack(">I", len(aad)) + aad + ciphertext


def unpack(blob: bytes, expected: dict, key) -> bytes:
    if not blob.startswith(MAGIC) or len(blob) < len(MAGIC) + 4:
        fail("Invalid encrypted-envelope header")
    size = struct.unpack(">I", blob[len(MAGIC):len(MAGIC) + 4])[0]
    if size < 1 or size > 8192:
        fail("Envelope header exceeds bound")
    start = len(MAGIC) + 4
    aad = blob[start:start + size]
    header = json.loads(aad)
    if set(header) != {"recipient", "nonce", "wrapped_key"} or canonical(header) != aad or header["recipient"] != expected:
        fail("Envelope belongs to a different run, key, commit or candidate")
    if fingerprint(key.public_key()) != expected["public_key_sha256"]:
        fail("Receiver private key does not match recipient metadata")
    nonce = base64.b64decode(header["nonce"], validate=True)
    wrapped = base64.b64decode(header["wrapped_key"], validate=True)
    if len(nonce) != 12 or len(wrapped) != 384:
        fail("Unexpected crypto parameter length")
    plaintext_size = expected["size"]
    ciphertext = blob[start + size:]
    if len(ciphertext) != plaintext_size + 16:
        fail("Ciphertext size mismatch")
    aes_key = key.decrypt(wrapped, oaep())
    if len(aes_key) != 32:
        fail("Unexpected AES key length")
    payload = AESGCM(aes_key).decrypt(nonce, ciphertext, aad)
    if len(payload) != plaintext_size or hashlib.sha256(payload).hexdigest() != expected["sha256"]:
        fail("Decrypted ZIP differs from the pre-approved exact candidate")
    return payload


def seal(root: Path, package: Path, output: Path, expected_fingerprint: str) -> None:
    value = metadata(root)
    public = serialization.load_pem_public_key((root / "public" / "public.pem").read_bytes())
    if not isinstance(public, rsa.RSAPublicKey) or public.key_size != 3072 or public.public_numbers().e != 65537:
        fail("Unexpected recipient RSA key")
    if fingerprint(public) != value["public_key_sha256"] or fingerprint(public) != expected_fingerprint:
        fail("Public key differs from the independently verified Actions recipient")
    if package.stat().st_size != SIZE or digest(package) != SHA256:
        fail("Source ZIP differs from the approved candidate")
    payload = package.read_bytes()
    if len(payload) != SIZE or hashlib.sha256(payload).hexdigest() != SHA256:
        fail("Source ZIP changed while reading")
    blob = pack(payload, value, public)
    write_exclusive(output, blob)
    print(json.dumps({"envelope_bytes": len(blob), "envelope_sha256": hashlib.sha256(blob).hexdigest(),
                      "run_id": value["run_id"], "attempt": value["attempt"], "public_key_sha256": fingerprint(public)}))


def receive(root: Path, timeout: int) -> None:
    value = metadata(root)
    if os.environ.get("GITHUB_REPOSITORY") != REPOSITORY or os.environ.get("GITHUB_RUN_ID") != value["run_id"] or os.environ.get("GITHUB_RUN_ATTEMPT") != value["attempt"] or os.environ.get("GITHUB_SHA") != value["commit"]:
        fail("Recipient metadata does not match this Actions execution")
    url = f'https://lajkto.eu/cath/downloads/qa/windows-133-{value["run_id"]}-{value["attempt"]}.envelope'
    until = time.monotonic() + min(max(timeout, 30), 2700)
    limit = SIZE + 16 + 8192 + len(MAGIC) + 4
    print("Waiting for the run-specific encrypted envelope; no plaintext is public.", flush=True)
    while True:
        try:
            request = urllib.request.Request(url, headers={"Cache-Control": "no-cache"})
            with urllib.request.urlopen(request, timeout=30) as response:
                if response.geturl() != url or response.status != 200:
                    fail("Envelope endpoint redirected or returned a non-200 response")
                blob = response.read(limit + 1)
            if len(blob) > limit:
                fail("Encrypted-envelope download exceeds bound")
            break
        except urllib.error.HTTPError as error:
            if error.code != 404 or time.monotonic() >= until:
                fail(f"Encrypted envelope unavailable (HTTP {error.code})")
        except urllib.error.URLError:
            if time.monotonic() >= until:
                fail("Encrypted envelope retrieval timed out")
        time.sleep(10)
    private = serialization.load_pem_private_key((root / "private.pem").read_bytes(), password=None)
    payload = unpack(blob, value, private)
    write_exclusive(root / PACKAGE, payload)
    receipt = {"run_id": value["run_id"], "attempt": value["attempt"], "commit": value["commit"], "source_reference": value["source_reference"],
               "package": PACKAGE, "size": SIZE, "sha256": SHA256, "aes_gcm_authentication": "pass",
               "public_key_sha256": value["public_key_sha256"], "envelope_sha256": hashlib.sha256(blob).hexdigest()}
    write_exclusive(root / "results" / "private-delivery.json", canonical(receipt) + b"\n")
    (root / "private.pem").unlink()
    print("PASS: authenticated decryption and exact original ZIP SHA-256/size.", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="command", required=True)
    g = sub.add_parser("generate"); g.add_argument("--directory", type=Path, required=True)
    for name in ("run-id", "attempt", "commit", "source-reference"): g.add_argument("--" + name, required=True)
    s = sub.add_parser("seal"); s.add_argument("--directory", type=Path, required=True)
    s.add_argument("--package", type=Path, required=True); s.add_argument("--output", type=Path, required=True)
    s.add_argument("--verified-fingerprint", required=True)
    r = sub.add_parser("receive"); r.add_argument("--directory", type=Path, required=True); r.add_argument("--timeout", type=int, default=2400)
    args = parser.parse_args()
    if args.command == "generate": generate(args.directory, args.run_id, args.attempt, args.commit, args.source_reference)
    elif args.command == "seal": seal(args.directory, args.package, args.output, args.verified_fingerprint)
    elif args.command == "receive": receive(args.directory, args.timeout)


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        # Crypto/authentication failures must never print secret-bearing request state.
        print("FAILED:", type(error).__name__, file=sys.stderr)
        if isinstance(error, RuntimeError): print(str(error), file=sys.stderr)
        raise SystemExit(1)
