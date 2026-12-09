#!/usr/bin/env python3
"""Repackage the three pinned public Linux .33 payloads with qualified .34 GUIs.

Downloads and statically extracts packages; never runs their payloads. Complete
payload inventories must differ only at the GUI executable. Existing archives,
wallet data and native RPC are immutable. AppImage retains its original runtime.
"""
import argparse
import copy
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tarfile
import time
import urllib.request

from verify_packages_134 import image_offset, legacy_type2_md5, normalized_prefix

BASELINES = {
    "Ubuntu22": ("CATH-Wallet-1.0.33-Ubuntu22.04-amd64.deb", 59823256, "75c8887955ce8d10ded4bc36bb31ea41f09fc0be16551589b92898ad1b920325"),
    "Debian11": ("CATH-Wallet-1.0.33-Linux-Legacy-Debian11-x86_64.tar.gz", 89472366, "bd330647d6a9c25d4664436306bbe08ef4a0e390ad2fd53932269d11fbff7b52"),
    "AppImage": ("CATH-Wallet-1.0.33-Linux-x86_64.AppImage", 79788536, "901885f0fb50722b6e5f82f58d51fb12c827951b87e46ed194892d7cbce00e6c"),
}
RPC_SHA = "4ae474c5413f5025836d3e97a870adaca0ffdf2321984a06b339799b76ff39e5"


def sha(path):
    h = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def tree_manifest(root, exclude=()):
    result = {}
    for path in sorted(root.rglob("*")):
        relative = path.relative_to(root).as_posix()
        if any(relative == item or relative.startswith(item + "/") for item in exclude):
            continue
        st = path.lstat()
        row = {"mode": st.st_mode & 0o7777}
        if path.is_symlink():
            if not path.resolve().is_relative_to(root.resolve()):
                raise RuntimeError("Payload symlink escapes package: " + relative)
            row.update(type="symlink", target=os.readlink(path))
        elif path.is_file():
            row.update(type="file", bytes=st.st_size, sha256=sha(path))
        elif path.is_dir():
            row.update(type="directory")
        else:
            raise RuntimeError("Unexpected special payload file: " + relative)
        result[relative] = row
    return result


def changed(old, new):
    return sorted(key for key in old.keys() | new.keys() if old.get(key) != new.get(key))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True)
    parser.add_argument("--rootfs", type=Path, required=True)
    parser.add_argument("--build-receipt", default="finalized-build.json")
    parser.add_argument("--work-name", default="packaging")
    parser.add_argument("--baseline-dir", type=Path)
    args = parser.parse_args()
    stage, rootfs = args.stage.resolve(strict=True), args.rootfs.resolve(strict=True)
    guest = "/" + stage.relative_to(rootfs).as_posix()
    build = json.loads((stage / args.build_receipt).read_text())
    assert build["status"] == "passed"
    assert re.fullmatch(r"packaging(?:-[a-z0-9]+)?", args.work_name)
    work = stage / args.work_name
    work.mkdir()
    old_dir, assets = work / "baselines", work / "artifacts"
    old_dir.mkdir()
    assets.mkdir()
    (work / "tmp").mkdir(mode=0o700)
    task_env = dict(os.environ, TMPDIR=str(work / "tmp"), DPKG_DEB_THREADS_MAX="4")
    receipt = {"schema": "cath-linux-134-packages-v1", "status": "running",
               "source_commit": build["source_commit"], "build_receipt_sha256": sha(stage / args.build_receipt),
               "native_rpc_sha256": RPC_SHA, "baselines": {}, "assets": [], "comparisons": {},
               "package_payloads_executed": False, "stages": []}

    def save():
        (work / "package-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")

    def run(name, cmd, timeout=300):
        path = work / (name + ".log")
        with path.open("xb") as output:
            p = subprocess.run(cmd, stdout=output, stderr=subprocess.STDOUT, timeout=timeout, env=task_env)
        receipt["stages"].append({"name": name, "exit_code": p.returncode, "log_sha256": sha(path)})
        save()
        if p.returncode:
            raise RuntimeError(name + " failed: " + path.read_text(errors="replace")[-2000:])
        return path

    def inside(path):
        return "/" + path.relative_to(rootfs).as_posix()

    def root_command(*args):
        return ["sudo", "-n", "unshare", "--net", "chroot", str(rootfs), *args]

    save()
    try:
        binaries = {}
        for profile in ("legacy", "portable"):
            meta = build["profiles"][profile]
            binary = stage / meta["path"]
            assert sha(binary) == meta["sha256"] and binary.stat().st_size == meta["bytes"]
            dynamic = subprocess.check_output(["readelf", "-d", str(binary)], text=True)
            assert not re.search(r"RPATH|RUNPATH|NEEDED.*libcrypto", dynamic)
            assert not re.search(r" [Tt] (EVP_|OPENSSL_)", subprocess.check_output(["nm", "-D", str(binary)], text=True))
            symbols = subprocess.check_output(["readelf", "--version-info", str(binary)], text=True)
            versions = {tuple(map(int, x.split("."))) for x in re.findall(r"Name: GLIBC_([0-9.]+)", symbols)}
            assert max(versions) <= (2, 31)
            binaries[profile] = binary
        opener = urllib.request.build_opener(NoRedirect())
        for channel, (name, size, digest) in BASELINES.items():
            path = old_dir / name
            url = "https://lajkto.eu/cath/downloads/" + name
            if args.baseline_dir:
                original = args.baseline_dir / name
                assert original.stat().st_size == size and sha(original) == digest
                with original.open("rb") as src, path.open("xb") as handle:
                    shutil.copyfileobj(src, handle)
            else:
                with opener.open(url, timeout=120) as response, path.open("xb") as handle:
                    assert response.status == 200 and response.geturl() == url
                    count = 0
                    while chunk := response.read(1024 * 1024):
                        count += len(chunk)
                        assert count <= size
                        handle.write(chunk)
            assert path.stat().st_size == size and sha(path) == digest
            receipt["baselines"][channel] = {"name": name, "bytes": size, "sha256": digest}
            print("Verified baseline " + channel, flush=True)
        # DEB: extract without running maintainer scripts, replace the GUI, update Version only.
        old = old_dir / BASELINES["Ubuntu22"][0]
        ubuntu = work / "ubuntu"
        run("deb-extract", ["dpkg-deb", "--raw-extract", str(old), str(ubuntu)])
        before = tree_manifest(ubuntu, ("DEBIAN",))
        assert sha(ubuntu / "opt/cath-wallet/bin/cath-wallet-rpc") == RPC_SHA
        gui = ubuntu / "opt/cath-wallet/bin/cath-wallet"
        gui.write_bytes(binaries["portable"].read_bytes())
        control = ubuntu / "DEBIAN/control"
        original_control = control.read_text()
        assert original_control.count("Version: 1.0.33-1") == 1
        control.write_text(original_control.replace("Version: 1.0.33-1", "Version: 1.0.34-1", 1))
        after = tree_manifest(ubuntu, ("DEBIAN",))
        differences = changed(before, after)
        assert differences == ["opt/cath-wallet/bin/cath-wallet"]
        deb = assets / BASELINES["Ubuntu22"][0].replace("1.0.33", "1.0.34")
        run("deb-build", ["dpkg-deb", "--build", "--root-owner-group", str(ubuntu), str(deb)])
        receipt["comparisons"]["Ubuntu22"] = {"changed_paths": differences, "control_change": "Version only", "entries": len(before)}
        (work / "ubuntu-before.json").write_text(json.dumps(before, indent=2) + "\n")
        (work / "ubuntu-after.json").write_text(json.dumps(after, indent=2) + "\n")
        # Legacy archive: preserve every tar header/payload apart from the root version and GUI bytes.
        legacy = assets / BASELINES["Debian11"][0].replace("1.0.33", "1.0.34")
        old_manifest, new_manifest = {}, {}
        with tarfile.open(old_dir / BASELINES["Debian11"][0], "r:gz") as src, tarfile.open(legacy, "w:gz") as dst:
            members = src.getmembers()
            tops = {m.name.split("/")[0] for m in members}
            assert len(tops) == 1
            old_top = tops.pop()
            new_top = old_top.replace("1.0.33", "1.0.34")
            assert new_top != old_top
            for member in members:
                assert not member.name.startswith("/") and ".." not in Path(member.name).parts
                info = copy.copy(member)
                # PAX extended headers otherwise override the edited TarInfo
                # fields when serialized, including an old path or size.
                info.pax_headers = {k: v for k, v in member.pax_headers.items()
                                    if k not in ("path", "linkpath", "size")}
                relative = "/".join(member.name.split("/")[1:])
                info.name = new_top + ("/" + relative if relative else "")
                if member.islnk():
                    assert member.linkname.startswith(old_top + "/")
                    info.linkname = new_top + member.linkname[len(old_top):]
                row = {"mode": member.mode, "uid": member.uid, "gid": member.gid,
                       "type": member.type.decode("ascii"), "link": member.linkname, "bytes": member.size}
                data = src.extractfile(member).read() if member.isfile() else None
                if data is not None:
                    row["sha256"] = hashlib.sha256(data).hexdigest()
                old_manifest[relative] = row
                if relative == "bin/cath-wallet-rpc":
                    assert row["sha256"] == RPC_SHA
                if relative == "bin/cath-wallet":
                    data = binaries["legacy"].read_bytes()
                    info.size = len(data)
                    info.mtime = int(time.time())
                    info.pax_headers.pop("mtime", None)
                    row = dict(row, bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
                dst.addfile(info, io.BytesIO(data) if data is not None else None)
                new_manifest[relative] = row
        differences = changed(old_manifest, new_manifest)
        assert differences == ["bin/cath-wallet"]
        receipt["comparisons"]["Debian11"] = {"changed_paths": differences, "entries": len(old_manifest), "root_directory_renamed": True}
        (work / "legacy-before.json").write_text(json.dumps(old_manifest, indent=2) + "\n")
        (work / "legacy-after.json").write_text(json.dumps(new_manifest, indent=2) + "\n")
        # AppImage: locate a valid SquashFS 4 superblock, retaining the exact ELF runtime prefix.
        old = old_dir / BASELINES["AppImage"][0]
        data = old.read_bytes()
        offsets = []
        start = 0
        while True:
            offset = data.find(b"hsqs", start)
            if offset < 0:
                break
            if offset + 96 <= len(data):
                major, minor = struct.unpack_from("<HH", data, offset + 28)
                used = struct.unpack_from("<Q", data, offset + 40)[0]
                if major == 4 and minor == 0 and 96 <= used <= len(data) - offset:
                    offsets.append(offset)
            start = offset + 4
        assert len(offsets) == 1, offsets
        offset = offsets[0]
        appdir = work / "appdir"
        run("appimage-extract", root_command("/usr/bin/unsquashfs", "-no-progress", "-o", str(offset), "-d", inside(appdir), inside(old)))
        run("appimage-owner", ["sudo", "-n", "chown", "-R", str(os.getuid()) + ":" + str(os.getgid()), str(appdir)])
        before = tree_manifest(appdir)
        assert sha(appdir / "bin/cath-wallet-rpc") == RPC_SHA
        (appdir / "bin/cath-wallet").write_bytes(binaries["portable"].read_bytes())
        after = tree_manifest(appdir)
        differences = changed(before, after)
        assert differences == ["bin/cath-wallet"]
        squashfs = work / "cath134.squashfs"
        run("appimage-pack", root_command("/usr/bin/mksquashfs", inside(appdir), inside(squashfs),
                                         "-noappend", "-all-root", "-comp", "gzip", "-no-progress", "-processors", "4"))
        appimage = assets / BASELINES["AppImage"][0].replace("1.0.33", "1.0.34")
        with appimage.open("xb") as output:
            output.write(data[:offset])
            with squashfs.open("rb") as input_file:
                shutil.copyfileobj(input_file, output)
        appimage.chmod(0o755)
        # AppImage's reserved MD5 field describes the whole serialized image.
        # Validate the baseline algorithm, then update only this metadata field.
        old_offset, old_prefix, _, old_meta = image_offset(old)
        new_offset, _, _, new_meta = image_offset(appimage)
        assert old_offset == new_offset == offset
        assert legacy_type2_md5(old, old_meta) == old_meta[".digest_md5"]["stored_hex"]
        expected_prefix = normalized_prefix(old, offset, old_meta)
        assert normalized_prefix(appimage, offset, new_meta) == expected_prefix
        digest = legacy_type2_md5(appimage, new_meta)
        with appimage.open("r+b") as output:
            output.seek(new_meta[".digest_md5"]["offset"])
            assert output.write(bytes.fromhex(digest)) == 16
        _, final_prefix, _, final_meta = image_offset(appimage)
        assert legacy_type2_md5(appimage, final_meta) == final_meta[".digest_md5"]["stored_hex"] == digest
        assert normalized_prefix(appimage, offset, final_meta) == expected_prefix
        receipt["comparisons"]["AppImage"] = {"changed_paths": differences, "entries": len(before),
            "runtime_prefix_bytes": offset, "baseline_runtime_prefix_sha256": old_prefix,
            "candidate_runtime_prefix_sha256": final_prefix, "runtime_prefix_changed_only_in_digest": True,
            "runtime_code_unchanged": True, "normalized_runtime_prefix_sha256": hashlib.sha256(expected_prefix).hexdigest()}
        (work / "appimage-before.json").write_text(json.dumps(before, indent=2) + "\n")
        (work / "appimage-after.json").write_text(json.dumps(after, indent=2) + "\n")
        for channel, path in (("Ubuntu22", deb), ("Debian11", legacy), ("AppImage", appimage)):
            receipt["assets"].append({"channel": channel, "name": path.name, "bytes": path.stat().st_size, "sha256": sha(path)})
        (assets / "CATH-Wallet-1.0.34-Linux-SHA256SUMS.txt").write_text("".join(x["sha256"] + "  " + x["name"] + "\n" for x in receipt["assets"]))
        receipt["status"] = "passed"
    except Exception as error:
        receipt["status"] = "failed"
        receipt["error"] = type(error).__name__ + ": " + str(error)
        save()
        raise
    save()
    print(json.dumps(receipt, indent=2), flush=True)


if __name__ == "__main__":
    main()
