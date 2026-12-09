#!/usr/bin/env python3
"""Exercise the real native consent RPC contract in disposable, unfunded wallets.

No daemon is started or contacted; --offline disables daemon/DNS access. All
wallets, ring data and RPC login files live in a new private temporary directory
and are removed after the process exits. The receipt contains no private keys,
passwords, full addresses or signatures. This is native RPC qualification, not
an Android GUI migration or network transaction test.
"""
import argparse
import hashlib
import http.client
import json
import os
from pathlib import Path
import secrets
import socket
import subprocess
import tempfile
import time
import urllib.request

GENESIS = "699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb"
DOMAIN = "CATH/MAINNET/SWEEP-CONSENT/v1"


def sha256(value):
    return hashlib.sha256(value).hexdigest()


def run(rpc, scratch_root):
    receipt = {"schema": "cath-native-consent-roundtrip-v1", "status": "running",
               "rpc_sha256": sha256(rpc.read_bytes()), "rpc_name": rpc.name,
               "synthetic_wallets_only": True, "offline": True,
               "network_spends": 0, "android_gui_qualified": False, "checks": {}}
    checks = receipt["checks"]
    process, log = None, None
    port, login = None, None

    def stop():
        nonlocal process, log
        if process is not None and process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=5)
        if log is not None:
            log.close()
        process, log = None, None

    def call(method, params=None, allow_error=False):
        body = json.dumps({"jsonrpc": "2.0", "id": "consent-qa", "method": method,
                           "params": params or {}}).encode()
        conn = http.client.HTTPConnection("127.0.0.1", port, timeout=15)
        try:
            conn.request("POST", "/json_rpc", body, {"Content-Type": "application/json"})
            response = conn.getresponse()
            assert response.status == 401, "RPC did not require authentication"
            challenge = next(v for k, v in response.getheaders()
                             if k.lower() == "www-authenticate" and v.startswith("Digest "))
            response.read()
            fields = urllib.request.parse_keqv_list(urllib.request.parse_http_list(challenge[7:]))
            algorithm = fields.get("algorithm", "MD5")
            assert algorithm in ("MD5", "MD5-sess", "SHA-256", "SHA-256-sess")
            assert "auth" in fields["qop"].split(",")

            def digest(value):
                return hashlib.new("sha256" if algorithm.startswith("SHA-256") else "md5",
                                   value.encode()).hexdigest()

            cnonce, nc = secrets.token_hex(16), "00000001"
            ha1 = digest(login[0] + ":" + fields["realm"] + ":" + login[1])
            if algorithm.endswith("-sess"):
                ha1 = digest(ha1 + ":" + fields["nonce"] + ":" + cnonce)
            answer = digest(ha1 + ":" + fields["nonce"] + ":" + nc + ":" + cnonce +
                            ":auth:" + digest("POST:/json_rpc"))
            auth = {"username": login[0], "realm": fields["realm"], "nonce": fields["nonce"],
                    "uri": "/json_rpc", "response": answer, "cnonce": cnonce}
            if "opaque" in fields:
                auth["opaque"] = fields["opaque"]
            authorization = "Digest " + ", ".join(k + "=" + json.dumps(v) for k, v in auth.items())
            authorization += ", algorithm=" + algorithm + ", qop=auth, nc=" + nc
            conn.request("POST", "/json_rpc", body,
                         {"Content-Type": "application/json", "Authorization": authorization})
            response = conn.getresponse()
            assert response.status == 200, "Authenticated RPC failed"
            result = json.loads(response.read())
            if allow_error:
                return result
            assert "error" not in result and isinstance(result.get("result"), dict), \
                "RPC failed: " + method + " code=" + str(result.get("error", {}).get("code"))
            return result["result"]
        finally:
            conn.close()

    with tempfile.TemporaryDirectory(prefix="cath-consent-135-", dir=scratch_root) as tmp:
        work = Path(tmp)
        wallets, rings = work / "wallets", work / "rings"
        wallets.mkdir(mode=0o700)
        rings.mkdir(mode=0o700)

        def start(sequence):
            nonlocal process, log, port, login
            session = work / ("session-" + str(sequence))
            session.mkdir(mode=0o700)
            with socket.socket() as available:
                available.bind(("127.0.0.1", 0))
                port = available.getsockname()[1]
            log = (session / "process.log").open("xb")
            command = [str(rpc), "--offline", "--no-initial-sync", "--non-interactive",
                       "--wallet-dir", str(wallets), "--shared-ringdb-dir", str(rings),
                       "--rpc-bind-ip", "127.0.0.1", "--rpc-bind-port", str(port),
                       "--daemon-address", "127.0.0.1:1", "--rpc-ssl", "disabled",
                       "--daemon-ssl", "disabled", "--max-concurrency", "2",
                       "--log-file", str(session / "rpc.log"), "--log-level", "0"]
            env = dict(os.environ, TMPDIR=str(work))
            process = subprocess.Popen(command, cwd=session, env=env, stdin=subprocess.DEVNULL,
                                       stdout=log, stderr=subprocess.STDOUT, close_fds=True)
            login_path = session / ("monero-wallet-rpc." + str(port) + ".login")
            for attempt in range(100):
                assert process.poll() is None, "Native RPC exited before startup"
                if login_path.exists() and login_path.stat().st_size:
                    login = login_path.read_text().strip().split(":", 1)
                    assert len(login) == 2 and len(login[1]) >= 12
                    try:
                        version = call("get_version")
                        checks["digest_authenticated_rpc"] = True
                        receipt["rpc_version"] = version
                        return
                    except (ConnectionRefusedError, ConnectionResetError):
                        pass
                time.sleep(0.1)
            raise AssertionError("Native RPC startup timed out")

        try:
            start(1)
            password = secrets.token_urlsafe(32)
            call("create_wallet", {"filename": "qa-a", "password": password, "language": "English"})
            call("auto_refresh", {"enable": False})
            address = call("get_address")["address"]
            balance = call("get_balance")
            assert balance["balance"] == balance["unlocked_balance"] == 0
            checks["zero_balance"] = True
            fields = [DOMAIN, GENESIS, address, "b" * 64, "public", "account=0", "100000000",
                      "10000000", "a" * 64]
            message = "\n".join(fields)
            key = "cath/pq/sweep-consent/v1/" + sha256(message.encode())
            missing = call("get_attribute", {"key": key}, allow_error=True)
            assert missing.get("error", {}).get("code") == -45, "Unexpected missing attribute contract"
            receipt["missing_attribute_error_code"] = missing["error"]["code"]
            checks["missing_attribute_is_rpc_error"] = True
            signature = call("sign", {"data": message, "signature_type": "spend"})["signature"]
            verified = call("verify", {"data": message, "address": address, "signature": signature})
            assert verified["good"] is True and verified["version"] == 2 and verified["signature_type"] == "spend"
            checks["native_spend_signature_v2"] = True
            for label, index, changed in [("owner", 3, "c" * 64), ("genesis", 1, "1" * 64),
                                           ("domain", 0, DOMAIN + "/changed"), ("visibility", 4, "private"),
                                           ("account", 5, "account=1"), ("budget", 6, "200000000"),
                                           ("fee", 7, "20000000"), ("first_tx", 8, "d" * 64)]:
                altered = fields[:]
                altered[index] = changed
                invalid = call("verify", {"data": "\n".join(altered), "address": address, "signature": signature})
                assert invalid["good"] is False, "Altered " + label + " accepted"
                checks["reject_altered_" + label] = True
            view_signature = call("sign", {"data": message, "signature_type": "view"})["signature"]
            view_result = call("verify", {"data": message, "address": address, "signature": view_signature})
            assert view_result["good"] is True and view_result["version"] == 2 and view_result["signature_type"] == "view"
            checks["view_signature_is_distinguished"] = True
            call("set_attribute", {"key": key, "value": signature})
            call("store")
            call("close_wallet")
            stop()
            start(2)
            call("open_wallet", {"filename": "qa-a", "password": password})
            call("auto_refresh", {"enable": False})
            assert call("get_address")["address"] == address
            stored = call("get_attribute", {"key": key})["value"]
            assert stored == signature
            reopened = call("verify", {"data": message, "address": address, "signature": stored})
            assert reopened["good"] is True and reopened["version"] == 2 and reopened["signature_type"] == "spend"
            checks["stored_consent_survives_process_restart"] = True
            call("close_wallet")
            call("create_wallet", {"filename": "qa-b", "password": secrets.token_urlsafe(32), "language": "English"})
            call("auto_refresh", {"enable": False})
            other_address = call("get_address")["address"]
            assert other_address != address
            wrong_wallet = call("verify", {"data": message, "address": other_address, "signature": signature})
            assert wrong_wallet["good"] is False
            checks["reject_different_native_wallet"] = True
            call("close_wallet")
            receipt["status"] = "passed"
            receipt["message_sha256"] = sha256(message.encode())
        except Exception as error:
            receipt["status"] = "failed"
            receipt["failure"] = {"type": type(error).__name__, "message": str(error)}
        finally:
            stop()
    receipt["temporary_wallet_data_removed"] = True
    return receipt


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rpc", type=Path, required=True)
    parser.add_argument("--scratch-root", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    receipt = run(args.rpc.resolve(strict=True), args.scratch_root.resolve(strict=True))
    args.output.write_text(json.dumps(receipt, indent=2) + "\n")
    print(json.dumps(receipt))
    raise SystemExit(0 if receipt["status"] == "passed" else 1)
