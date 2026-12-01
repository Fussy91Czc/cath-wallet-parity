from pathlib import Path
from ctypes import CDLL, create_string_buffer, c_ulonglong
from ctypes.util import find_library
from urllib.error import HTTPError
from urllib.request import Request, urlopen
import base64
import hashlib
import json
import os
import secrets
import shutil
import socket
import subprocess
import tempfile
import time

def port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]

def post(url, payload):
    request = Request(url, json.dumps(payload).encode(), {"Content-Type": "application/json"})
    try:
        with urlopen(request, timeout=5) as reply:
            return reply.status, json.load(reply)
    except HTTPError as reply:
        return reply.code, json.load(reply)

def expect(status, result):
    assert result[0] == status, result
    return result[1]

def wait_for(process, ready, logfile):
    for _ in range(80):
        if process.poll() is not None:
            logfile.seek(0)
            raise RuntimeError(logfile.read()[-2000:])
        try:
            if ready():
                return
        except (OSError, ValueError):
            pass
        time.sleep(.1)
    raise RuntimeError("test service did not start")

def main():
    root = Path(__file__).resolve().parent
    runtime = Path(os.environ["CATH_QA_WALLET_RUNTIME"])
    verifier = Path(os.environ["CATH_QA_VERIFY_SPEND"])
    php = os.environ["CATH_QA_PHP"]
    php_ext = os.environ["CATH_QA_PHP_EXT"]
    sodium = CDLL(find_library("sodium"))
    assert sodium.sodium_init() >= 0
    with tempfile.TemporaryDirectory(prefix="cath-wallet-qa-") as work:
        work = Path(work)
        (work/"wallet").mkdir()
        (work/"service/db").mkdir(parents=True)
        shutil.copyfile(verifier, work/"service/cath-verify-spend")
        (work/"service/cath-verify-spend").chmod(0o700)
        rpc_port, php_port = port(), port()
        rpc_url = f"http://127.0.0.1:{rpc_port}/json_rpc"
        php_url = f"http://127.0.0.1:{php_port}/payment-voice.php"
        def rpc(method, params=None):
            result = expect(200, post(rpc_url, {"jsonrpc": "2.0", "id": "qa",
                "method": method, "params": params or {}}))
            assert "result" in result, (method, result)
            return result["result"]
        def sign(message, mode="spend"):
            return rpc("sign", {"data": message, "signature_type": mode})["signature"]
        with (work/"engine.log").open("w+") as wallet_log, (work/"php.log").open("w+") as php_log:
            engine = subprocess.Popen([str(runtime/"bin/cath-wallet-rpc"), "--wallet-dir", str(work/"wallet"),
                "--disable-rpc-login", "--daemon-address", "127.0.0.1:1", "--offline", "--rpc-bind-ip", "127.0.0.1",
                "--rpc-bind-port", str(rpc_port), "--rpc-ssl", "disabled", "--log-file", "/dev/null"],
                cwd=work, stdout=wallet_log, stderr=wallet_log,
                env={**os.environ, "LD_LIBRARY_PATH": str(runtime/"lib")})
            service = subprocess.Popen([php, "-n", "-d", f"extension_dir={php_ext}", "-d", "extension=pdo",
                "-d", "extension=pdo_sqlite", "-S", f"127.0.0.1:{php_port}", "-t", str(root)],
                cwd=work, stdout=php_log, stderr=php_log,
                env={**os.environ, "LD_LIBRARY_PATH": os.environ.get("CATH_QA_PHP_LIB", ""),
                     "CATH_VOICE_TEST_PATH": str(work/"service")})
            try:
                wait_for(engine, lambda: "version" in rpc("get_version"), wallet_log)
                wait_for(service, lambda: post(php_url, {"action":"health"})[0] == 200, php_log)
                accounts = {}
                keys = {}
                for name in ["receiver", "sender", "other"]:
                    password = secrets.token_hex(24)
                    rpc("create_wallet", {"filename": name, "password": password, "language": "English"})
                    address = rpc("get_address", {"account_index":0})["address"]
                    accounts[name] = (address,password)
                    seed = hashlib.blake2b(b"CATH-VOICE-X25519-V1", digest_size=32,
                         key=bytes.fromhex(rpc("query_key", {"key_type":"view_key"})["key"])).digest()
                    pub, private = create_string_buffer(32), create_string_buffer(32)
                    assert sodium.crypto_box_seed_keypair(pub, private, seed) == 0
                    keys[name] = (pub.raw, private.raw)
                    if name == "receiver":
                        msg = f"CATH-VOICE-REGISTER-1\n{address}\n{pub.raw.hex()}"
                        registration = {"action":"register", "address":address, "key":pub.raw.hex()}
                        expect(403, post(php_url, registration | {"signature":sign(msg, "view")}))
                        signed = registration | {"signature":sign(msg)}
                        expect(200, post(php_url, signed))
                        expect(200, post(php_url, signed))
                        expect(403, post(php_url, signed | {"key":"00"*32}))
                    rpc("close_wallet")

                rec, _ = accounts["receiver"]
                sender, password = accounts["sender"]
                other, wrong_password = accounts["other"]
                rpc("open_wallet", {"filename":"sender","password":password})
                lookup = expect(200, post(php_url, {"action":"key","address":rec}))
                assert lookup["key"] == keys["receiver"][0].hex()
                assert "payment-v1" in lookup["formats"]
                assert rpc("verify", {"address":rec, "data":f"CATH-VOICE-REGISTER-1\n{rec}\n{lookup['key']}",
                                      "signature":lookup["signature"]})["signature_type"] == "spend"
                deterministic_id = "37"*32
                raw = b"OggS" + secrets.token_bytes(220)
                cipher = create_string_buffer(len(raw)+48)
                assert sodium.crypto_box_seal(cipher, raw, c_ulonglong(len(raw)), keys["receiver"][0]) == 0
                digest = hashlib.sha256(cipher.raw).hexdigest()
                # The transport only stores the proof. CATH verifies the output proof locally
                # during playback. This request deliberately transfers no live coins.
                proof = "OutProofV2" + "A"*132
                msg = "\n".join(["CATH-VOICE-UPLOAD-1", sender, rec, deterministic_id, digest, lookup["key"], "ogg", proof])
                upload = {"action":"upload","from":sender,"to":rec,"id":deterministic_id,"format":"ogg",
                         "proof":proof,"key":lookup["key"],"ciphertext":base64.b64encode(cipher.raw).decode(),
                         "signature":sign(msg)}
                expect(403, post(php_url, upload | {"id":"38"*32}))
                expect(200, post(php_url, upload))
                expect(200, post(php_url, upload))
                rpc("close_wallet")
                rpc("open_wallet", {"filename":"other", "password":wrong_password})
                stamp, nonce = str(int(time.time())), secrets.token_hex(16)
                receive_msg = f"CATH-VOICE-INBOX-1\n{rec}\n{deterministic_id}\n{stamp}\n{nonce}"
                fetch = {"action":"inbox","address":rec,"id":deterministic_id,"timestamp":stamp,"nonce":nonce}
                expect(403, post(php_url, fetch | {"signature":sign(receive_msg)}))
                rpc("close_wallet")
                rpc("open_wallet", {"filename":"receiver","password":accounts["receiver"][1]})
                received = expect(200, post(php_url, fetch | {"signature":sign(receive_msg)}))
                blob = base64.b64decode(received["ciphertext"], validate=True)
                assert received["proof"] == proof and received["format"] == "ogg"
                decrypted = create_string_buffer(len(raw))
                assert sodium.crypto_box_seal_open(decrypted, blob, c_ulonglong(len(blob)), *keys["other"]) == -1
                assert sodium.crypto_box_seal_open(decrypted, blob, c_ulonglong(len(blob)), *keys["receiver"]) == 0
                assert raw == decrypted.raw

                # Exercise the new encrypted text format through the real HTTP
                # and SQLite service, retaining native spend signatures. All
                # wallets are fresh, offline fixtures and contain no funds.
                text = "Ahoj! Díky za pomoc.\nPlatba za prosinec 🎄"
                samples = [
                    {"version": 1, "text": text},
                    {"version": 1, "text": text, "audio": {
                        "format": "ogg", "data": base64.b64encode(raw).decode()}},
                    # Near the largest supported MP3 plus text that requires
                    # JSON escaping. This catches HTTP/base64 envelope regressions.
                    {"version": 1, "text": '"' * 4096, "audio": {
                        "format": "mp3", "data": base64.b64encode(
                            (b"\xff\xfb\xd4\x00" + bytes(764)) * 666).decode()}},
                ]
                expected_ids = [deterministic_id]
                for number, envelope in enumerate(samples, 41):
                    rpc("close_wallet")
                    rpc("open_wallet", {"filename": "sender", "password": password})
                    txid = f"{number:02x}" * 32
                    payload = json.dumps(envelope, ensure_ascii=False,
                                         separators=(",", ":")).encode("utf-8")
                    ciphertext = create_string_buffer(len(payload) + 48)
                    assert sodium.crypto_box_seal(ciphertext, payload, c_ulonglong(len(payload)), keys["receiver"][0]) == 0
                    digest = hashlib.sha256(ciphertext.raw).hexdigest()
                    canonical = "\n".join(["CATH-VOICE-UPLOAD-1", sender, rec, txid,
                                            digest, lookup["key"], "payment-v1", proof])
                    message_upload = {"action": "upload", "from": sender, "to": rec,
                        "id": txid, "format": "payment-v1", "proof": proof,
                        "key": lookup["key"], "ciphertext": base64.b64encode(ciphertext.raw).decode(),
                        "signature": sign(canonical)}
                    # The signed format and ciphertext are both immutable.
                    expect(400 if len(ciphertext.raw) <= 176 or len(ciphertext.raw) > 256048 else 403,
                           post(php_url, message_upload | {"format": "ogg"}))
                    expect(403, post(php_url, message_upload | {"id": "fe" * 32}))
                    expect(400, post(php_url, message_upload | {
                        "ciphertext": base64.b64encode(bytes(704049)).decode()}))
                    expect(200, post(php_url, message_upload))
                    expect(200, post(php_url, message_upload))
                    altered = create_string_buffer(len(payload) + 48)
                    assert sodium.crypto_box_seal(altered, payload, c_ulonglong(len(payload)), keys["receiver"][0]) == 0
                    changed_digest = hashlib.sha256(altered.raw).hexdigest()
                    changed_canonical = canonical.replace(digest, changed_digest)
                    expect(409, post(php_url, message_upload | {
                        "ciphertext": base64.b64encode(altered.raw).decode(),
                        "signature": sign(changed_canonical)}))
                    rpc("close_wallet")
                    rpc("open_wallet", {"filename": "receiver", "password": accounts["receiver"][1]})
                    stamp, nonce = str(int(time.time())), secrets.token_hex(16)
                    receive_msg = f"CATH-VOICE-INBOX-1\n{rec}\n{txid}\n{stamp}\n{nonce}"
                    text_received = expect(200, post(php_url, {"action": "inbox", "address": rec,
                        "id": txid, "timestamp": stamp, "nonce": nonce, "signature": sign(receive_msg)}))
                    received_cipher = base64.b64decode(text_received["ciphertext"], validate=True)
                    clear = create_string_buffer(len(received_cipher) - 48)
                    assert sodium.crypto_box_seal_open(clear, received_cipher, c_ulonglong(len(received_cipher)), *keys["receiver"]) == 0
                    assert text_received["format"] == "payment-v1"
                    assert json.loads(clear.raw) == envelope
                    expected_ids.append(txid)
                stamp, nonce = str(int(time.time())), secrets.token_hex(16)
                index_message = f"CATH-VOICE-INDEX-1\n{rec}\n{stamp}\n{nonce}"
                index = expect(200, post(php_url, {"action": "index", "address": rec,
                    "timestamp": stamp, "nonce": nonce, "signature": sign(index_message)}))
                assert set(expected_ids) <= set(index["ids"])
                vs = "56530a0001234567"
                invoice = rpc("make_integrated_address", {"standard_address":rec,"payment_id":vs})
                decoded = rpc("split_integrated_address", {"integrated_address":invoice["integrated_address"]})
                assert decoded["standard_address"] == rec and decoded["payment_id"] == vs
                print("CATH native signatures, signed key registration, encrypted audio/text/combined delivery, "
                      "tampering, immutable conflicting submission, authenticated index, wrong-recipient rejection, "
                      "duplicate submission and VS passed.")
            finally:
                for process in [engine, service]:
                    if process.poll() is None:
                        process.terminate()
                    process.wait(10)

if __name__ == "__main__":
    main()
