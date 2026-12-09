#!/usr/bin/env python3
"""Read-only public-feed verification through the unchanged shipping C++ parser.

prepare builds only the small local HTML checker and tests retained snapshots;
it performs no network request. live requires an explicit invocation after feed
promotion, performs three bounded unauthenticated HTTPS GETs, and preserves each
original response and parser result. No wallet, RPC, package or GUI is executed.
Only newly created evidence directories beneath lajkto-engine are written.
"""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import ssl
import subprocess
import sys
import tempfile
import urllib.request

ROOT = Path("/home/sentinelx/lajkto-engine")
OLD = ROOT / "cath-android-134-feed-wnycgy6t"
HEADER_SHA = "07d0656da3a3d287a0439b986ea35fdcd1f44de58239e6d77af4817261420984"
CHECKER_SOURCE_SHA = "d08dffdf7d521db132e3411a929e88f9491167c819b4b6d5243439fad3220602"
SOURCE_COMMIT = "0216ee347155699b2cfe88f0766c66857ae84d78"
LIMIT = 256 * 1024
LANGUAGES = ("cs", "en", "de")
EXPECTED = {
    "Android": {"version": "1.0.34", "path": "/cath/downloads/CATH-Wallet-Android-arm64-1.0.34.apk"},
    "Windows": {"version": "1.0.31", "path": "/cath/downloads/CATH-Wallet-1.0.31-Windows-x64.zip"},
    "Ubuntu22": {"version": "1.0.34", "path": "/cath/downloads/CATH-Wallet-1.0.34-Ubuntu22.04-amd64.deb"},
    "Debian11": {"version": "1.0.34", "path": "/cath/downloads/CATH-Wallet-1.0.34-Linux-Legacy-Debian11-x86_64.tar.gz"},
    "AppImage": {"version": "1.0.34", "path": "/cath/downloads/CATH-Wallet-1.0.34-Linux-x86_64.AppImage"},
    "Debian13": {"version": None, "path": ""},
    "Unsupported": {"version": None, "path": ""},
}


def need(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def now():
    return datetime.now(timezone.utc).isoformat()


def write_json(path, value):
    with Path(path).open("x") as output:
        output.write(json.dumps(value, indent=2) + "\n")


def owned(path):
    value = Path(path).resolve()
    need(value.is_relative_to(ROOT) and value != ROOT and value.is_dir(), "Not a dedicated lajkto-engine directory")
    return value


def parse(stage, page, expected, output):
    assertions = [name + "=" + (row["version"] or "none") for name, row in expected.items()]
    result = subprocess.run([str(stage / "check-release-channels"), str(page), *assertions],
                            capture_output=True, timeout=15)
    with output.with_suffix(".stdout.log").open("xb") as handle:
        handle.write(result.stdout)
    with output.with_suffix(".stderr.log").open("xb") as handle:
        handle.write(result.stderr)
    selected = json.loads(result.stdout)
    return {"exit_code": result.returncode, "selected": selected,
            "exact_versions_and_paths": result.returncode == 0 and selected == expected,
            "stdout_sha256": hashlib.sha256(result.stdout).hexdigest(),
            "stderr_sha256": hashlib.sha256(result.stderr).hexdigest()}


def prepare(inputs):
    inputs = owned(inputs)
    header133, header134 = inputs / "walletrelease-133.h", inputs / "walletrelease-134.h"
    checker = inputs / "cath-check-release-channels.cpp"
    need(sha(header133) == sha(header134) == HEADER_SHA and header133.read_bytes() == header134.read_bytes(),
         "Shipping parser changed between reviewed public .33 and .34 sources")
    need(sha(checker) == CHECKER_SOURCE_SHA, "C++ checker source differs")
    proof = json.loads((inputs / "source-identity.json").read_text())
    need(proof["byte_identical"] is True and proof["checker"]["sha256"] == CHECKER_SOURCE_SHA,
         "Source identity proof differs")
    need({row["version"] for row in proof["headers"]} == {"1.0.33", "1.0.34"}
         and all(row["sha256"] == HEADER_SHA and row["bytes"] == 1778 for row in proof["headers"]),
         "Public source header references differ")
    stage = Path(tempfile.mkdtemp(prefix="cath-linux-134-feed-checker-", dir=ROOT))
    (stage / "tmp").mkdir()
    print(json.dumps({"stage": str(stage)}), flush=True)
    shutil.copyfile(header134, stage / "walletrelease.h")
    shutil.copyfile(checker, stage / "cath-check-release-channels.cpp")
    shutil.copyfile(inputs / "source-identity.json", stage / "source-identity.json")
    shutil.copyfile(__file__, stage / "verify_live_feed_134.py")
    environment = dict(os.environ)
    environment["TMPDIR"] = str(stage / "tmp")
    flags = subprocess.run(["pkg-config", "--cflags", "--libs", "Qt6Core"], capture_output=True, text=True, check=True).stdout
    qt = subprocess.run(["pkg-config", "--modversion", "Qt6Core"], capture_output=True, text=True, check=True).stdout.strip()
    command = ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-fPIC", "-I", str(stage),
               str(stage / "cath-check-release-channels.cpp"), *shlex.split(flags), "-o", str(stage / "check-release-channels")]
    build = subprocess.run(command, env=environment, capture_output=True, timeout=90)
    with (stage / "build.stdout.log").open("xb") as handle:
        handle.write(build.stdout)
    with (stage / "build.stderr.log").open("xb") as handle:
        handle.write(build.stderr)
    need(build.returncode == 0, "Standalone checker compilation failed; original logs retained")
    old = json.loads((OLD / "shipping-parser.json").read_text())
    need(old["shipping_header_sha256"] == HEADER_SHA and old["status"] == "passed", "Retained parser evidence differs")
    offline = []
    for language in LANGUAGES:
        before = next(row for row in old["languages"] if row["language"] == language)
        page = OLD / (language + ".html")
        need(sha(page) == before["sha256"] and page.stat().st_size == before["bytes"] <= LIMIT,
             "Retained original HTML changed")
        expected = json.loads(before["parser_stdout"])
        result = parse(stage, page, expected, stage / ("offline-" + language))
        need(result["exact_versions_and_paths"], "New checker differs on retained original page")
        offline.append({"language": language, "html_sha256": sha(page), **result})
    receipt = {"schema": "cath-linux-134-feed-checker-preparation-v1", "status": "passed", "prepared_at_utc": now(),
               "header_sha256": HEADER_SHA, "checker_source_sha256": CHECKER_SOURCE_SHA,
               "source_identity_sha256": sha(stage / "source-identity.json"),
               "script_sha256": sha(stage / "verify_live_feed_134.py"),
               "checker_sha256": sha(stage / "check-release-channels"), "checker_rebuilt": True,
               "compiler": subprocess.run(["g++", "--version"], capture_output=True, text=True, check=True).stdout,
               "qt_version": qt, "compile_command": command,
               "build_stdout_sha256": sha(stage / "build.stdout.log"), "build_stderr_sha256": sha(stage / "build.stderr.log"),
               "retained_parser_receipt_sha256": sha(OLD / "shipping-parser.json"), "offline_checks": offline,
               "network_requests": 0, "wallet_or_rpc_execution": False, "production_mutations": False}
    write_json(stage / "prepare.json", receipt)
    print(json.dumps({"status": "prepared-offline", "stage": str(stage), "checker_sha256": receipt["checker_sha256"]}), flush=True)


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, request, fp, code, message, headers, new_url):
        return None


def live(stage):
    stage = owned(stage)
    prepared = json.loads((stage / "prepare.json").read_text())
    need(prepared["status"] == "passed" and prepared["network_requests"] == 0, "Missing offline preparation")
    need(sha(stage / "check-release-channels") == prepared["checker_sha256"]
         and sha(stage / "walletrelease.h") == HEADER_SHA
         and sha(stage / "cath-check-release-channels.cpp") == CHECKER_SOURCE_SHA
         and sha(stage / "source-identity.json") == prepared["source_identity_sha256"]
         and sha(__file__) == prepared["script_sha256"], "Prepared checker inputs changed")
    output = Path(tempfile.mkdtemp(prefix="cath-linux-134-live-feed-", dir=ROOT))
    print(json.dumps({"evidence_directory": str(output)}), flush=True)
    shutil.copyfile(stage / "prepare.json", output / "prepare.json")
    shutil.copyfile(stage / "source-identity.json", output / "source-identity.json")
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}), NoRedirect(),
                                        urllib.request.HTTPSHandler(context=ssl.create_default_context()))
    languages = []
    for language in LANGUAGES:
        url = "https://lajkto.eu/cath/mainnet/?lang=" + language
        row = {"language": language, "url": url, "requested_at_utc": now()}
        try:
            request = urllib.request.Request(url, headers={"Accept-Encoding": "identity", "Cache-Control": "no-cache",
                "Pragma": "no-cache", "User-Agent": "CATH-shipping-parser-134-read-only-verification"}, method="GET")
            with opener.open(request, timeout=30) as response:
                row.update({"http_status": response.status, "response_url": response.geturl(),
                            "headers": list(response.headers.items())})
                data = response.read(LIMIT + 1)
                with (output / (language + ".html")).open("xb") as handle:
                    handle.write(data)
                row.update({"bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(),
                            "body_saved": True, "body_capture_complete": False})
                need(response.status == 200 and response.geturl() == url, "Unexpected HTTP response or redirect")
                need(response.headers.get("Content-Encoding", "identity").lower() == "identity", "Unexpected encoded response")
                need(len(data) <= LIMIT, "Response exceeds shipping updater page limit")
                if response.headers.get("Content-Length") is not None:
                    need(len(data) == int(response.headers["Content-Length"]), "Incomplete HTTP response")
                row["body_capture_complete"] = True
            row["parser"] = parse(stage, output / (language + ".html"), EXPECTED, output / (language + "-parser"))
            need(row["parser"]["exact_versions_and_paths"], "Shipping parser selected unexpected versions or paths")
            row["status"] = "passed"
        except Exception as error:
            row["status"] = "failed"
            row["failure_type"] = type(error).__name__
            row["failure_message"] = str(error)
        row["finished_at_utc"] = now()
        write_json(output / (language + "-http.json"), row)
        languages.append(row)
    passed = all(row["status"] == "passed" for row in languages)
    receipt = {"schema": "cath-linux-134-live-shipping-parser-v1", "status": "passed" if passed else "failed",
               "checked_at_utc": now(), "source_commit": SOURCE_COMMIT,
               "shipping_header_sha256": HEADER_SHA, "checker_source_sha256": CHECKER_SOURCE_SHA,
               "checker_sha256": prepared["checker_sha256"], "checker_rebuilt": True,
               "qt_version": prepared["qt_version"], "prepare_receipt_sha256": sha(output / "prepare.json"),
               "source_identity_sha256": sha(output / "source-identity.json"), "script_sha256": sha(__file__),
               "expected_channels": EXPECTED, "languages": languages, "https_get_attempts": 3,
               "authentication_sent": False, "redirects_allowed": False, "response_limit_bytes": LIMIT,
               "original_html_saved": all(row.get("body_saved") and row.get("body_capture_complete") for row in languages),
               "wallet_or_rpc_execution": False, "production_mutations": False}
    write_json(output / "shipping-parser.json", receipt)
    print(json.dumps({"status": receipt["status"], "evidence_directory": str(output)}), flush=True)
    return 0 if passed else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("prepare", "live"))
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    if args.mode == "prepare":
        prepare(args.directory)
        return 0
    return live(args.directory)


if __name__ == "__main__":
    raise SystemExit(main())
