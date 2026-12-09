#!/usr/bin/env python3
"""Qualify actual Linux .33 -> .34 GUI upgrades using empty synthetic wallets.

Creates a fresh directory, a disposable overlay and new user/mount/PID/network
namespaces. The only network interface is loopback. A fixture CA is trusted only
in the overlay. A browser-boundary stub records the GUI's requested URL; this
helper downloads its bytes over verified fixture TLS and performs the user's
installation/portable replacement. Screenshots require separate human review.

No production wallet, host trust store, published package or base root is edited.
Run only against the reviewed Linux .34 candidate bytes. This is functional QA,
not an antivirus verdict, funded-migration test or AppImage FUSE qualification.
"""
from __future__ import annotations

import argparse
import ctypes
import hashlib
import http.client
import http.server
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import signal
import socket
import ssl
import subprocess as sp
import sys
import tarfile
import tempfile
import threading
import time
import urllib.request

RPC_SHA = "4ae474c5413f5025836d3e97a870adaca0ffdf2321984a06b339799b76ff39e5"
BASELINES = {
    "ubuntu22": {"name": "CATH-Wallet-1.0.33-Ubuntu22.04-amd64.deb", "bytes": 59823256,
                 "sha256": "75c8887955ce8d10ded4bc36bb31ea41f09fc0be16551589b92898ad1b920325"},
    "debian11": {"name": "CATH-Wallet-1.0.33-Linux-Legacy-Debian11-x86_64.tar.gz", "bytes": 89472366,
                 "sha256": "bd330647d6a9c25d4664436306bbe08ef4a0e390ad2fd53932269d11fbff7b52"},
    "appimage": {"name": "CATH-Wallet-1.0.33-Linux-x86_64.AppImage", "bytes": 79788536,
                 "sha256": "901885f0fb50722b6e5f82f58d51fb12c827951b87e46ed194892d7cbce00e6c"},
}


def need(condition, message):
    if not condition:
        raise RuntimeError(message)


def digest(path):
    with Path(path).open("rb") as handle:
        return hashlib.file_digest(handle, "sha256").hexdigest()


def json_write(path, data):
    Path(path).write_text(json.dumps(data, indent=2) + "\n")


def stop(process, group=False):
    if process is None or process.poll() is not None:
        return
    def send(sig):
        if group:
            os.killpg(process.pid, sig)
        else:
            process.send_signal(sig)
    send(signal.SIGTERM)
    try:
        process.wait(timeout=5)
    except sp.TimeoutExpired:
        send(signal.SIGKILL)
        process.wait(timeout=5)


def prepare(args):
    baseline = BASELINES[args.channel]
    old_path, new_path = args.baseline.resolve(), args.candidate.resolve()
    need(old_path.name == baseline["name"] and old_path.stat().st_size == baseline["bytes"]
         and digest(old_path) == baseline["sha256"], "Public .33 baseline identity mismatch")
    new_name = baseline["name"].replace("1.0.33", "1.0.34")
    need(new_path.name == new_name and new_path.stat().st_size == args.bytes
         and digest(new_path) == args.sha256, "Reviewed .34 candidate identity mismatch")
    need(args.base_root.is_dir() and (args.base_root / "usr/bin/Xvfb").is_file(), "QA base root lacks Xvfb")
    parent = args.output_parent.resolve()
    need(parent.is_dir() and (parent.as_posix() == "/home/sentinelx/lajkto-engine" or parent.as_posix().startswith("/home/sentinelx/lajkto-engine/")),
         "QA parent must be an existing dedicated lajkto-engine directory")
    scratch = Path(tempfile.mkdtemp(prefix="cath-linux-134-upgrade-" + args.channel + "-", dir=parent))
    scratch.chmod(0o700)
    for sub in ("root", "upper", "work", "home", "root-home", "run", "tmp", "inputs", "certs"):
        (scratch / sub).mkdir(mode=0o700)
    (scratch / "tmp").chmod(0o1777)
    case = {"channel": args.channel, "base_root": str(args.base_root.resolve()),
            "baseline": baseline, "candidate": {"name": new_name, "bytes": args.bytes,
            "sha256": args.sha256, "gui_sha256": args.gui_sha256},
            "source_commit": args.source_commit, "script_sha256": digest(__file__),
            "host_namespaces": {name: os.readlink("/proc/self/ns/" + name) for name in ("user", "mnt", "pid", "net")}}
    for label, src in (("old", old_path), ("new", new_path)):
        extension = ".AppImage" if args.channel == "appimage" else ".deb" if args.channel == "ubuntu22" else ".tar.gz"
        dest = scratch / "inputs" / (label + extension)
        shutil.copyfile(src, dest)
        dest.chmod(0o755 if args.channel == "appimage" else 0o644)
        need(digest(dest) == (baseline if label == "old" else case["candidate"])["sha256"], "Copied input differs")
    json_write(scratch / "case.json", case)
    shutil.copyfile(__file__, scratch / "test.py")
    shutil.copyfile(Path(__file__).with_name("upgrade_134_namespace.sh"), scratch / "runner.sh")
    certs = scratch / "certs"
    with (scratch / "certificate-creation.log").open("xb") as log:
        commands = [
            ["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1", "-subj", "/CN=CATH isolated Linux QA",
             "-addext", "basicConstraints=critical,CA:TRUE", "-addext", "keyUsage=critical,keyCertSign,cRLSign",
             "-addext", "subjectKeyIdentifier=hash", "-keyout", str(certs / "ca.key"), "-out", str(certs / "ca.crt")],
            ["openssl", "req", "-new", "-newkey", "rsa:2048", "-nodes", "-subj", "/CN=lajkto.eu", "-keyout", str(certs / "server.key"), "-out", str(certs / "server.csr")],
        ]
        (certs / "extensions.cnf").write_text("basicConstraints=critical,CA:FALSE\n"
                                             "keyUsage=critical,digitalSignature,keyEncipherment\n"
                                             "subjectKeyIdentifier=hash\nauthorityKeyIdentifier=keyid,issuer\n"
                                             "subjectAltName=DNS:lajkto.eu\nextendedKeyUsage=serverAuth\n")
        commands.append(["openssl", "x509", "-req", "-in", str(certs / "server.csr"), "-CA", str(certs / "ca.crt"), "-CAkey", str(certs / "ca.key"), "-CAcreateserial", "-days", "1", "-extfile", str(certs / "extensions.cnf"), "-out", str(certs / "server.crt")])
        commands.append(["openssl", "verify", "-x509_strict", "-purpose", "sslserver", "-verify_hostname", "lajkto.eu",
                         "-CAfile", str(certs / "ca.crt"), str(certs / "server.crt")])
        for command in commands:
            sp.run(command, check=True, stdout=log, stderr=sp.STDOUT, timeout=30)
    for path in certs.glob("*.key"):
        path.chmod(0o600)
    print(json.dumps({"qa_directory": str(scratch), "channel": args.channel}), flush=True)
    command = ["unshare", "--user", "--map-root-user", "--mount", "--pid", "--fork", "--net", "--mount-proc", "--kill-child=SIGKILL", "/bin/bash", str(scratch / "runner.sh"), str(scratch)]
    started = time.monotonic()
    with (scratch / "run.log").open("xb") as log:
        process = sp.Popen(command, stdout=log, stderr=sp.STDOUT, start_new_session=True)
        timed_out = False
        try:
            code = process.wait(timeout=900)
        except sp.TimeoutExpired:
            timed_out = True
            stop(process, group=True)
            code = process.returncode
    (scratch / "run.exit").write_text(str(code) + "\n")
    json_write(scratch / "execution.json", {"exit_code": code, "timeout": timed_out,
               "elapsed_seconds": round(time.monotonic() - started, 3), "log_sha256": digest(scratch / "run.log"),
               "candidate_sha256": args.sha256, "published": False})
    print(json.dumps({"qa_directory": str(scratch), "exit_code": code, "timeout": timed_out}), flush=True)
    return 0 if code == 0 and not timed_out else 1


def inside(scratch):
    s = scratch.resolve()
    case = json.loads((s / "case.json").read_text())
    need(all(os.readlink("/proc/self/ns/" + name) != old for name, old in case["host_namespaces"].items()),
         "Refusing runtime outside all four disposable namespaces")
    interfaces = json.loads((s / "network.json").read_text())
    need(len(interfaces) == 1 and interfaces[0]["ifname"] == "lo", "Non-loopback network interface present")
    r, wallet_home = s / "root", s / "home"
    channel = case["channel"]
    environment = ["/usr/bin/env", "-i", "PATH=/usr/local/sbin:/usr/sbin:/sbin:/usr/local/bin:/usr/bin:/bin",
                   "XDG_DATA_HOME=/home/data", "XDG_CONFIG_HOME=/home/config", "XDG_CACHE_HOME=/home/cache",
                   "XDG_RUNTIME_DIR=/run", "LC_ALL=C.UTF-8", "TMPDIR=/tmp", "DEBIAN_FRONTEND=noninteractive",
                   "QT_QPA_PLATFORM=offscreen", "QT_QUICK_BACKEND=software", "APPIMAGE_EXTRACT_AND_RUN=1"]
    def run(*command, label=None, timeout=40):
        result = sp.run(["chroot", str(r), *environment, *command], capture_output=True, timeout=timeout)
        if label:
            (s / (label + ".log")).write_bytes(result.stdout + result.stderr)
        need(result.returncode == 0, (label or str(command[0])) + " failed (exit " + str(result.returncode) + ")")
        return result.stdout.decode(errors="replace").strip()
    def extract_tar(archive, target):
        target.mkdir()
        with tarfile.open(archive) as handle:
            handle.extractall(target, filter="data")
        dirs = list(target.iterdir())
        need(len(dirs) == 1 and dirs[0].is_dir() and not dirs[0].is_symlink(), "Unexpected portable archive root")
        return dirs[0]
    def in_chroot(path):
        return "/home/" + path.relative_to(wallet_home).as_posix()
    old_launch = ["/usr/bin/cath-wallet"]
    old_rpc_base = "/opt/cath-wallet"
    os_version = run("/bin/cat", "/etc/os-release", label="os-release")
    glibc = run("/usr/bin/getconf", "GNU_LIBC_VERSION")
    need('ID=ubuntu' in os_version and 'VERSION_ID="22.04"' in os_version if channel != "debian11" else 'ID=debian' in os_version and 'VERSION_ID="11"' in os_version, "Wrong QA operating system")
    if channel == "ubuntu22":
        run("/usr/bin/dpkg", "--configure", "fontconfig-config", "libfontconfig1", "fontconfig", label="fontconfig-configure")
        run("/usr/bin/dpkg", "-i", "/mnt/old.deb", label="install-old")
        need(run("/usr/bin/dpkg-query", "-W", "-f=${Version}", "cath-wallet") == "1.0.33-1", "Old installed version differs")
    elif channel == "debian11":
        old_dir = extract_tar(s / "inputs/old.tar.gz", wallet_home / "old-portable")
        old_rpc_base = in_chroot(old_dir)
        old_launch = [old_rpc_base + "/run-cath-wallet.sh"]
    else:
        (s / "tmp/extract-old").mkdir()
        run("/bin/sh", "-ec", "cd /tmp/extract-old; exec /mnt/old.AppImage --appimage-extract", label="extract-old-appimage", timeout=60)
        old_rpc_base = "/tmp/extract-old/squashfs-root"
        old_launch = ["/mnt/old.AppImage", "--appimage-extract-and-run"]
    need("1.0.33" in run(*old_launch, "--version", label="old-version"), "Actual .33 package version differs")
    port = 46219
    wallet_dir = "/home/data/Catholic Coin/CATH Wallet/native-mainnet"
    wallet_path = wallet_home / "data/Catholic Coin/CATH Wallet/native-mainnet"
    wallet_path.mkdir(parents=True, mode=0o700)
    password, marker = secrets.token_hex(18), "synthetic-linux-134-" + channel
    rpc_methods = {"get_version", "create_wallet", "open_wallet", "get_address", "get_balance", "add_address_book", "get_address_book", "store", "close_wallet"}
    def rpc(method, params=None):
        need(method in rpc_methods, "Unapproved QA RPC method")
        request = urllib.request.Request("http://127.0.0.1:" + str(port) + "/json_rpc", data=json.dumps({"jsonrpc": "2.0", "id": "qa", "method": method, "params": params or {}}).encode(), headers={"Content-Type": "application/json"})
        with urllib.request.urlopen(request, timeout=8) as response:
            result = json.load(response)
        need("error" not in result, "Synthetic RPC " + method + " returned an error")
        return result["result"]
    def start_rpc(base):
        need(digest(r / (base.lstrip("/") + "/bin/cath-wallet-rpc")) == RPC_SHA, "Unreviewed native RPC bytes")
        process = sp.Popen(["chroot", str(r), *environment, "LD_LIBRARY_PATH=" + base + "/lib", base + "/bin/cath-wallet-rpc", "--offline", "--non-interactive", "--wallet-dir", wallet_dir, "--rpc-bind-ip", "127.0.0.1", "--rpc-bind-port", str(port), "--daemon-address", "127.0.0.1:46220", "--disable-rpc-login", "--log-file", "/dev/null", "--log-level", "0"], stdout=sp.DEVNULL, stderr=sp.DEVNULL)
        try:
            for _ in range(50):
                need(process.poll() is None, "Synthetic RPC exited")
                try:
                    rpc("get_version")
                    return process
                except OSError:
                    time.sleep(.2)
            raise RuntimeError("Synthetic RPC readiness timeout")
        except BaseException:
            stop(process)
            raise
    process = start_rpc(old_rpc_base)
    try:
        rpc("create_wallet", {"filename": "cath", "password": password, "language": "English"})
        address = rpc("get_address", {"account_index": 0})["address"]
        need(len(address) > 90 and rpc("get_balance", {"account_index": 0})["balance"] == 0, "Nonempty or invalid synthetic wallet")
        rpc("add_address_book", {"address": address, "description": marker})
        rpc("store")
        rpc("close_wallet")
    finally:
        stop(process)
    key_path = wallet_path / "cath.keys"
    key_before, inode_before = digest(key_path), key_path.stat().st_ino
    cfg = wallet_home / "config/Catholic Coin/CATH Wallet.conf"
    cfg.parent.mkdir(parents=True, exist_ok=True)
    cfg.write_text("[security]\nshowPostQuantumReminder=false\n[updates]\nautomatic=true\n")
    candidate = case["candidate"]
    name = candidate["name"]
    wanted = "https://lajkto.eu/cath/downloads/" + name
    other = "CATH-Wallet-1.0.99-Ubuntu22.04-amd64.deb" if channel == "appimage" else "CATH-Wallet-1.0.99-Linux-x86_64.AppImage"
    candidate_input = s / "inputs" / ("new.AppImage" if channel == "appimage" else "new.deb" if channel == "ubuntu22" else "new.tar.gz")
    need(digest(candidate_input) == candidate["sha256"], "Candidate changed before serving")
    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            with (s / "requests.log").open("a") as log:
                log.write(self.path + "\n")
            if self.path == "/cath/mainnet/":
                body = ('<html><body><a href="/cath/downloads/' + name + '">Update</a><a href="/cath/downloads/' + other + '">Other platform</a></body></html>').encode()
                self.send_response(200)
                self.send_header("Content-Type", "text/html")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            elif self.path == "/cath/downloads/" + name:
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(candidate["bytes"]))
                self.end_headers()
                with candidate_input.open("rb") as handle:
                    shutil.copyfileobj(handle, self.wfile)
            else:
                self.send_error(404)
        def log_message(self, *args):
            pass
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 443), Handler)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(s / "certs/server.crt", s / "certs/server.key")
    server.socket = context.wrap_socket(server.socket, server_side=True)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    app = xserver = None
    x11 = display = None
    def launch(command, label):
        with (s / (label + ".log")).open("xb") as log:
            return sp.Popen(["chroot", str(r), *environment, "DISPLAY=:97", "QT_QPA_PLATFORM=xcb", "BROWSER=/usr/local/bin/qa-browser", "XDG_CURRENT_DESKTOP=QA", "SSL_CERT_FILE=/etc/ssl/certs/ca-certificates.crt", *command], stdout=log, stderr=sp.STDOUT, start_new_session=True)
    screenshots = []
    try:
        xserver = launch(["/usr/bin/Xvfb", ":97", "-screen", "0", "1180x780x24", "-nolisten", "tcp", "-ac"], "xvfb")
        for _ in range(50):
            if Path("/tmp/.X11-unix/X97").exists():
                break
            need(xserver.poll() is None, "Xvfb exited")
            time.sleep(.1)
        x11, xt = ctypes.CDLL("libX11.so.6"), ctypes.CDLL("libXtst.so.6")
        x11.XOpenDisplay.argtypes, x11.XOpenDisplay.restype = [ctypes.c_char_p], ctypes.c_void_p
        display = x11.XOpenDisplay(b":97")
        need(bool(display), "No isolated X display")
        for function, types in {"XTestFakeMotionEvent": [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_ulong], "XTestFakeButtonEvent": [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong], "XTestFakeKeyEvent": [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]}.items():
            getattr(xt, function).argtypes = types
        x11.XFlush.argtypes = [ctypes.c_void_p]
        x11.XStringToKeysym.argtypes, x11.XStringToKeysym.restype = [ctypes.c_char_p], ctypes.c_ulong
        x11.XKeysymToKeycode.argtypes, x11.XKeysymToKeycode.restype = [ctypes.c_void_p, ctypes.c_ulong], ctypes.c_ubyte
        def click(x, y):
            xt.XTestFakeMotionEvent(display, 0, x, y, 0)
            xt.XTestFakeButtonEvent(display, 1, 1, 0)
            xt.XTestFakeButtonEvent(display, 1, 0, 0)
            x11.XFlush(display)
            time.sleep(.35)
        def type_password():
            for char in password:
                code = x11.XKeysymToKeycode(display, x11.XStringToKeysym(char.encode()))
                need(code != 0, "No keycode for synthetic password")
                xt.XTestFakeKeyEvent(display, code, 1, 0)
                xt.XTestFakeKeyEvent(display, code, 0, 0)
            x11.XFlush(display)
        def snap(label):
            path = s / (label + ".png")
            sp.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-f", "x11grab", "-video_size", "1180x780", "-i", ":97", "-frames:v", "1", "-threads", "1", "-y", str(path)], check=True, timeout=10)
            screenshots.append({"path": path.name, "bytes": path.stat().st_size, "sha256": digest(path)})
        def unlock(prefix):
            click(590, 551)
            time.sleep(.9)
            snap(prefix + "-locked")
            click(700, 278)
            type_password()
            click(700, 329)
            time.sleep(4)
            need(app.poll() is None, "Wallet exited during GUI unlock")
            snap(prefix + "-unlocked")
        app = launch(old_launch, "old-gui")
        for _ in range(60):
            need(app.poll() is None, "Old GUI exited")
            if (s / "requests.log").exists():
                break
            time.sleep(.25)
        time.sleep(1)
        snap("old-cover")
        # Preserve the reviewed .33 settings layout at 1180x780; actual unlock is
        # qualified after replacement, while old native creation proves lineage.
        click(1100, 33)
        time.sleep(1)
        xt.XTestFakeMotionEvent(display, 0, 800, 550, 0)
        for _ in range(10):
            xt.XTestFakeButtonEvent(display, 5, 1, 0)
            xt.XTestFakeButtonEvent(display, 5, 0, 0)
            x11.XFlush(display)
            time.sleep(.12)
        time.sleep(.8)
        snap("update-before")
        prior_checks = (s / "requests.log").read_text().splitlines().count("/cath/mainnet/")
        click(703, 462)
        for _ in range(40):
            if (s / "requests.log").read_text().splitlines().count("/cath/mainnet/") > prior_checks:
                break
            need(app.poll() is None, "Old GUI exited during manual update check")
            time.sleep(.1)
        need((s / "requests.log").read_text().splitlines().count("/cath/mainnet/") > prior_checks,
             "Manual update check did not reach the fixture")
        time.sleep(.5)
        snap("update-offer")
        click(703, 544)
        browser_log = wallet_home / "browser-open.log"
        for _ in range(40):
            if browser_log.exists():
                break
            need(app.poll() is None, "Old GUI exited before browser boundary")
            time.sleep(.25)
        need(browser_log.exists() and browser_log.read_text().splitlines() == [wanted], "Wrong or missing desktop update URL")
        tls = ssl.create_default_context(cafile=str(s / "certs/ca.crt"))
        class LocalTLS(http.client.HTTPSConnection):
            def connect(self):
                self.sock = tls.wrap_socket(socket.create_connection(("127.0.0.1", 443), timeout=10), server_hostname="lajkto.eu")
        connection = LocalTLS("lajkto.eu", context=tls, timeout=20)
        connection.request("GET", "/cath/downloads/" + name)
        response = connection.getresponse()
        need(response.status == 200 and int(response.getheader("Content-Length", "0")) == candidate["bytes"], "Download response identity mismatch")
        downloaded = wallet_home / name
        with downloaded.open("xb") as out:
            count = 0
            while chunk := response.read(1024 * 1024):
                count += len(chunk)
                need(count <= candidate["bytes"], "Download exceeds reviewed length")
                out.write(chunk)
        connection.close()
        need(downloaded.stat().st_size == candidate["bytes"] and digest(downloaded) == candidate["sha256"], "Downloaded candidate differs")
        stop(app, group=True)
        app = None
        need(digest(key_path) == key_before and key_path.stat().st_ino == inode_before, "Old GUI changed synthetic key identity")
        if channel == "ubuntu22":
            run("/usr/bin/dpkg", "-i", "/home/" + name, label="install-new")
            need(run("/usr/bin/dpkg-query", "-W", "-f=${Version}", "cath-wallet") == "1.0.34-1", "New installed version differs")
            new_rpc_base, new_launch = "/opt/cath-wallet", ["/usr/bin/cath-wallet"]
        elif channel == "debian11":
            new_dir = extract_tar(downloaded, wallet_home / "new-portable")
            new_rpc_base = in_chroot(new_dir)
            new_launch = [new_rpc_base + "/run-cath-wallet.sh"]
        else:
            downloaded.chmod(0o755)
            (s / "tmp/extract-new").mkdir()
            run("/bin/sh", "-ec", "cd /tmp/extract-new; exec \"$1\" --appimage-extract", "sh", "/home/" + name, label="extract-new-appimage", timeout=60)
            new_rpc_base = "/tmp/extract-new/squashfs-root"
            new_launch = ["/home/" + name, "--appimage-extract-and-run"]
        need(digest(r / (new_rpc_base.lstrip("/") + "/bin/cath-wallet")) == candidate["gui_sha256"], "Installed GUI differs from reviewed build")
        need(digest(key_path) == key_before and key_path.stat().st_ino == inode_before, "Upgrade changed key bytes or inode")
        process = start_rpc(new_rpc_base)
        try:
            rpc("open_wallet", {"filename": "cath", "password": password})
            need(rpc("get_address", {"account_index": 0})["address"] == address, "Synthetic address changed")
            contacts = rpc("get_address_book", {"entries": []})["entries"]
            need(len(contacts) == 1 and contacts[0]["address"] == address and contacts[0]["description"] == marker, "Synthetic contact changed")
            need(rpc("get_balance", {"account_index": 0})["balance"] == 0, "Synthetic balance changed")
            rpc("close_wallet")
        finally:
            stop(process)
        need("1.0.34" in run(*new_launch, "--version", label="new-version"), "New package launcher version differs")
        app = launch(new_launch, "new-gui")
        time.sleep(3)
        need(app.poll() is None, "New GUI exited")
        snap("new-cover")
        unlock("new")
        stop(app, group=True)
        app = None
        need(digest(key_path) == key_before and key_path.stat().st_ino == inode_before, "New GUI changed synthetic key identity")
        json_write(s / "receipt.json", {"schema": "cath-linux-upgrade-134-v1", "channel": channel,
            "old_version": "1.0.33", "new_version": "1.0.34", "source_commit": case["source_commit"],
            "baseline": case["baseline"], "candidate": candidate, "glibc": glibc,
            "actual_old_gui_update_url": wanted, "higher_other_channel_not_selected": True,
            "complete_download_sha256": digest(downloaded), "download_installed_or_replaced": True,
            "installed_gui_sha256": candidate["gui_sha256"], "native_rpc_sha256": RPC_SHA,
            "same_key_bytes_and_inode": True, "synthetic_key_sha256": key_before,
            "same_address_and_contact": True, "same_original_password": True, "zero_balance": True,
            "synthetic_address_sha256": hashlib.sha256(address.encode()).hexdigest(),
            "normal_new_gui_alive_after_unlock_actions": True, "screenshots": screenshots,
            "visual_review": "pending", "real_browser_automated": False, "fixture_tls": True,
            "only_loopback_network": True, "real_wallet_access": False, "real_transaction_relay": False,
            "funded_migration_test": False, "appimage_fuse_test": False, "publication_performed": False})
    finally:
        if display:
            x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
            x11.XCloseDisplay(display)
        stop(app, group=True)
        stop(xserver, group=True)
        server.shutdown()
        server.server_close()
    print(json.dumps({"status": "scripted-upgrade-passed", "channel": channel, "visual_review": "pending"}), flush=True)


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--inside":
        scratch = Path(sys.argv[2])
        try:
            inside(scratch)
        except BaseException as error:
            json_write(scratch / "failure.json", {"type": type(error).__name__, "message": str(error) if isinstance(error, RuntimeError) else "See original run.log", "published": False})
            raise
        return 0
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--channel", required=True, choices=BASELINES)
    parser.add_argument("--base-root", required=True, type=Path)
    parser.add_argument("--baseline", required=True, type=Path)
    parser.add_argument("--candidate", required=True, type=Path)
    parser.add_argument("--bytes", required=True, type=int)
    parser.add_argument("--sha256", required=True)
    parser.add_argument("--gui-sha256", required=True)
    parser.add_argument("--source-commit", required=True)
    parser.add_argument("--output-parent", required=True, type=Path)
    args = parser.parse_args()
    need(re.fullmatch(r"[0-9a-f]{64}", args.sha256) and re.fullmatch(r"[0-9a-f]{64}", args.gui_sha256)
         and re.fullmatch(r"[0-9a-f]{40}", args.source_commit) and 0 < args.bytes <= 512 * 1024 * 1024, "Invalid reviewed candidate metadata")
    return prepare(args)


if __name__ == "__main__":
    raise SystemExit(main())
