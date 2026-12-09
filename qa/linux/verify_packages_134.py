#!/usr/bin/env python3
"""Independently verify final serialized Linux .34 packages against public .33.

DEB/TAR contents are read as streams, never installed or executed. AppImages are
read as ELF/SquashFS data and extracted only by unsquashfs into fresh directories
inside the supplied build root. No package runtime or wallet RPC is launched.
"""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import struct
import subprocess
import tarfile
import tempfile

SOURCE_COMMIT = "0216ee347155699b2cfe88f0766c66857ae84d78"
APPIMAGE_DIGEST_SOURCE = "https://github.com/AppImage/appimagetool/blob/11d54c9acc7f246df1398050a4b880314ac76862/src/digest.c"
RPC_SHA = "4ae474c5413f5025836d3e97a870adaca0ffdf2321984a06b339799b76ff39e5"
BASELINES = {
    "Ubuntu22": ("CATH-Wallet-1.0.33-Ubuntu22.04-amd64.deb", 59823256, "75c8887955ce8d10ded4bc36bb31ea41f09fc0be16551589b92898ad1b920325"),
    "Debian11": ("CATH-Wallet-1.0.33-Linux-Legacy-Debian11-x86_64.tar.gz", 89472366, "bd330647d6a9c25d4664436306bbe08ef4a0e390ad2fd53932269d11fbff7b52"),
    "AppImage": ("CATH-Wallet-1.0.33-Linux-x86_64.AppImage", 79788536, "901885f0fb50722b6e5f82f58d51fb12c827951b87e46ed194892d7cbce00e6c"),
}


def need(condition, message):
    if not condition:
        raise RuntimeError(message)


def now():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def digest_file(path, algorithm="sha256"):
    digest = hashlib.new(algorithm)
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def safe_name(name):
    path = PurePosixPath(name)
    need(not path.is_absolute() and ".." not in path.parts, "Unsafe archive entry: " + name)
    return "/".join(part for part in path.parts if part != ".")


def relative_name(name, top):
    name = safe_name(name)
    if top is None:
        return name
    need(name == top or name.startswith(top + "/"), "Unexpected serialized archive root: " + name)
    return name[len(top):].lstrip("/")


def tar_inventory(archive, top=None, capture=False):
    """Use resolved TarInfo fields, so stale PAX path/size overrides are visible."""
    result, contents = {}, {}
    for member in archive:
        name = relative_name(member.name, top)
        need(name not in result, "Duplicate serialized archive entry: " + name)
        row = {"mode": member.mode, "uid": member.uid, "gid": member.gid,
               "uname": member.uname, "gname": member.gname}
        if member.isfile():
            row.update(type="file", bytes=member.size)
            digest, md5, count = hashlib.sha256(), hashlib.md5(), 0
            data = bytearray() if capture else None
            stream = archive.extractfile(member)
            need(stream is not None, "Missing file payload: " + name)
            for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                count += len(chunk)
                digest.update(chunk)
                md5.update(chunk)
                if data is not None:
                    need(count <= 8 * 1024 * 1024, "Unexpectedly large DEB control file")
                    data.extend(chunk)
            need(count == member.size, "Truncated archive file: " + name)
            row.update(sha256=digest.hexdigest(), md5=md5.hexdigest())
            if data is not None:
                contents[name] = bytes(data)
        elif member.isdir():
            row.update(type="directory")
        elif member.issym():
            row.update(type="symlink", target=member.linkname)
        elif member.islnk():
            row.update(type="hardlink", target=relative_name(member.linkname, top))
        else:
            raise RuntimeError("Unsupported special archive entry: " + name)
        # Preserve non-time extended metadata too; path/size/linkpath are already
        # applied by tarfile, and numeric ownership has its own fields above.
        extended = {k: v for k, v in member.pax_headers.items()
                    if k not in {"path", "linkpath", "size", "mtime", "atime", "ctime",
                                 "uid", "gid", "uname", "gname"}}
        if extended:
            row["extended_metadata"] = extended
        result[name] = row
    for name, row in result.items():
        if row["type"] != "hardlink":
            continue
        target, visited = row["target"], {name}
        while True:
            need(target in result and target not in visited, "Invalid hardlink: " + name)
            visited.add(target)
            linked = result[target]
            if linked["type"] == "hardlink":
                target = linked["target"]
                continue
            need(linked["type"] == "file", "Hardlink does not resolve to a file: " + name)
            break
    return result, contents


def read_deb_tar(path, kind, logfile):
    with logfile.open("xb") as errors:
        process = subprocess.Popen(["dpkg-deb", kind, str(path)], stdout=subprocess.PIPE, stderr=errors)
        try:
            with tarfile.open(fileobj=process.stdout, mode="r|") as archive:
                result = tar_inventory(archive, capture=(kind == "--ctrl-tarfile"))
            # Consume tar-record padding before closing the pipe, so a valid
            # dpkg-deb writer cannot receive SIGPIPE after tarfile sees EOF.
            while process.stdout.read(1024 * 1024):
                pass
            process.stdout.close()
            code = process.wait(timeout=120)
            need(code == 0, "dpkg-deb failed: " + logfile.name)
            return result
        except BaseException:
            process.kill()
            process.wait()
            raise


def verify_gui_only(before, after, gui, rpc, expected_gui):
    need(before.keys() == after.keys(), "Package path inventory changed")
    need(gui in before and rpc in before, "Required GUI/RPC entry missing")
    for name in before:
        if name != gui:
            need(before[name] == after[name], "Unexpected payload or metadata change: " + name)
    old_meta = {k: v for k, v in before[gui].items() if k not in {"bytes", "sha256", "md5"}}
    new_meta = {k: v for k, v in after[gui].items() if k not in {"bytes", "sha256", "md5"}}
    need(old_meta == new_meta and new_meta["type"] == "file", "GUI file metadata changed")
    need(after[gui]["sha256"] == expected_gui["sha256"] and after[gui]["bytes"] == expected_gui["bytes"],
         "Final packaged GUI differs from finalized build")
    need(before[gui]["sha256"] != after[gui]["sha256"], "GUI was not updated")
    for inventory in (before, after):
        need(inventory[rpc]["type"] == "file" and inventory[rpc]["sha256"] == RPC_SHA,
             "Native RPC identity changed")
    return {"entries": len(before), "changed_paths": [gui], "rpc_sha256": RPC_SHA,
            "gui_sha256": after[gui]["sha256"], "gui_bytes": after[gui]["bytes"],
            "mode_and_ownership_preserved": True, "links_and_other_payloads_preserved": True,
            "all_other_entries_identical": True}


def image_offset(path):
    """Find SquashFS after the complete ELF runtime without running that runtime."""
    data = path.read_bytes()
    need(data[:4] == b"\x7fELF" and data[8:11] == b"AI\x02", "Not a type-2 ELF AppImage")
    need(data[4:6] == b"\x02\x01", "Expected little-endian ELF64 AppImage")
    header = struct.unpack_from("<16sHHIQQQIHHHHHH", data)
    shoff, shsize, shnum = header[6], header[11], header[12]
    need(shnum > 0 and shsize >= 64 and shoff + shsize * shnum <= len(data), "Invalid ELF section table")
    elf_end = max(header[8], header[5] + header[9] * header[10], shoff + shsize * shnum)
    sections = [struct.unpack_from("<IIQQQQIIQQ", data, shoff + i * shsize) for i in range(shnum)]
    for section in sections:
        if section[1] != 8:  # SHT_NOBITS has no file payload.
            elf_end = max(elf_end, section[4] + section[5])
    need(elf_end <= len(data), "ELF section extends beyond image")
    need(header[13] < shnum, "Invalid ELF section-name table")
    name_section = sections[header[13]]
    names = data[name_section[4]:name_section[4] + name_section[5]]
    embedded_metadata = {}
    for section in sections:
        need(section[0] < len(names), "Invalid ELF section name")
        name = names[section[0]:].split(b"\0", 1)[0].decode("ascii")
        if name in {".sha256_sig", ".sig_key", ".digest_md5", ".upd_info"}:
            payload = data[section[4]:section[4] + section[5]]
            embedded_metadata[name] = {"offset": section[4], "bytes": len(payload),
                                       "nonzero_bytes": sum(b != 0 for b in payload)}
            if name == ".digest_md5":
                need(len(payload) == 16, "Unexpected MD5 field width")
                embedded_metadata[name]["stored_hex"] = payload.hex()
            else:
                need(not any(payload), "Populated AppImage signature/update metadata requires review: " + name)
    need(set(embedded_metadata) == {".digest_md5", ".sha256_sig", ".sig_key", ".upd_info"},
         "Expected reserved AppImage metadata sections are missing")
    candidates, start = [], elf_end
    while True:
        pos = data.find(b"hsqs", start)
        if pos < 0:
            break
        start = pos + 4
        if pos + 96 > len(data):
            continue
        block_size = struct.unpack_from("<I", data, pos + 12)[0]
        compression, block_log = struct.unpack_from("<HH", data, pos + 20)
        major, minor = struct.unpack_from("<HH", data, pos + 28)
        used = struct.unpack_from("<Q", data, pos + 40)[0]
        if (major, minor) == (4, 0) and 12 <= block_log <= 20 and block_size == 1 << block_log \
                and 1 <= compression <= 6 and 96 <= used <= len(data) - pos:
            candidates.append(pos)
    need(len(candidates) == 1, "Expected one valid post-ELF SquashFS superblock")
    offset = candidates[0]
    return offset, hashlib.sha256(data[:offset]).hexdigest(), elf_end, embedded_metadata


def legacy_type2_md5(path, metadata):
    """Match the pinned appimagetool digest.c chunk semantics exactly.

    This legacy routine does not equal ordinary MD5 with zeroed sections. Its
    skipped buffer bytes and final short chunk retain earlier chunk contents.
    The first complete chunk initializes that buffer for these pinned images.
    We verify compatibility against the original .33 embedded digest before
    accepting a corrected .34 digest. Release integrity uses SHA-256 separately.
    """
    data = path.read_bytes()
    need(len(data) > 4096 and min(metadata[x]["offset"] for x in
         (".digest_md5", ".sha256_sig", ".sig_key")) >= 4096, "Unsupported legacy digest layout")
    position, left, skip = 0, len(data), 0
    buffer, digest = bytearray(4096), hashlib.md5()

    def read(count, destination):
        nonlocal position
        payload = data[position:position + count]
        position += len(payload)
        buffer[destination:destination + len(payload)] = payload

    while left > 0:
        current, available = position, 4096
        if skip > 0:
            skipped = 4096 if skip % 4096 == 0 else skip % 4096
            available -= skipped
            skip -= skipped
            position += skipped
        for name in (".digest_md5", ".sha256_sig", ".sig_key"):
            offset, length = metadata[name]["offset"], metadata[name]["bytes"]
            if offset and length and 0 < offset - current < 4096:
                begin = (offset - current) % 4096
                read(begin, 0)
                available -= begin + length
                if available < 0:
                    skip, available = -available, 0
                position += 4096 - available - begin
        if available > 0:
            read(available, 4096 - available)
        digest.update(buffer)
        left -= 4096
    return digest.hexdigest()


def normalized_prefix(path, offset, metadata):
    prefix = bytearray(path.read_bytes()[:offset])
    field = metadata[".digest_md5"]
    begin, size = field["offset"], field["bytes"]
    need(begin + size <= offset, "Digest field is outside runtime prefix")
    prefix[begin:begin + size] = bytes(size)
    return bytes(prefix)


def directory_inventory(root):
    result = {}
    for path in [root, *sorted(root.rglob("*"))]:
        name = path.relative_to(root).as_posix()
        if name == ".":
            name = ""
        stat = path.lstat()
        row = {"mode": stat.st_mode & 0o7777, "uid": stat.st_uid, "gid": stat.st_gid}
        if path.is_symlink():
            row.update(type="symlink", target=os.readlink(path))
        elif path.is_file():
            row.update(type="file", bytes=stat.st_size, sha256=digest_file(path))
        elif path.is_dir():
            row.update(type="directory")
        else:
            raise RuntimeError("Special SquashFS entry: " + name)
        attrs = os.listxattr(path, follow_symlinks=False)
        if attrs:
            row["xattrs"] = {key: os.getxattr(path, key, follow_symlinks=False).hex() for key in sorted(attrs)}
        result[name] = row
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True)
    parser.add_argument("--rootfs", type=Path, required=True)
    parser.add_argument("--build-receipt", default="finalized-build.json")
    parser.add_argument("--package-dir", type=Path, default=Path("packaging"),
                        help="Package directory relative to stage, or an absolute path within stage")
    args = parser.parse_args()
    stage, rootfs = args.stage.resolve(strict=True), args.rootfs.resolve(strict=True)
    stage.relative_to(rootfs)
    packaging = (stage / args.package_dir).resolve(strict=True)
    packaging.relative_to(stage)
    work = Path(tempfile.mkdtemp(prefix="serialized-verify-", dir=packaging))
    receipt = {"schema": "cath-linux-134-serialized-package-verification-v1", "status": "running",
               "started_utc": now(), "source_commit": SOURCE_COMMIT,
               "package_payloads_executed": False, "network_used": False, "checks": {}}

    def write_json(path, value):
        path.write_text(json.dumps(value, indent=2) + "\n")

    def save():
        write_json(work / "verification.json", receipt)

    def record_inventories(channel, before, after):
        refs = {}
        for label, value in (("before", before), ("after", after)):
            path = work / (channel + "-" + label + ".json")
            write_json(path, value)
            refs[label] = {"name": path.name, "sha256": digest_file(path)}
        receipt["checks"][channel]["inventories"] = refs
        save()

    def unpack_image(path, label, offset):
        target = work / label
        log = work / (label + ".log")
        cmd = ["sudo", "-n", "unshare", "--net", "chroot", str(rootfs), "/usr/bin/unsquashfs",
               "-no-progress", "-o", str(offset), "-d", "/" + target.relative_to(rootfs).as_posix(),
               "/" + path.relative_to(rootfs).as_posix()]
        with log.open("xb") as output:
            p = subprocess.run(cmd, stdout=output, stderr=subprocess.STDOUT, timeout=300)
        need(p.returncode == 0, "Static SquashFS extraction failed: " + label)
        return directory_inventory(target)

    save()
    print(json.dumps({"verification_directory": str(work)}), flush=True)
    try:
        build_path = (stage / args.build_receipt).resolve(strict=True)
        build_path.relative_to(stage)
        build = json.loads(build_path.read_text())
        packaged = json.loads((packaging / "package-receipt.json").read_text())
        need(build["status"] == "passed" and build["source_commit"] == SOURCE_COMMIT, "Wrong or failed finalized build")
        need(packaged["status"] == "passed" and packaged["source_commit"] == SOURCE_COMMIT, "Wrong or failed package receipt")
        need(packaged["build_receipt_sha256"] == digest_file(build_path), "Package used a different build receipt")
        guis = {}
        for profile in ("legacy", "portable"):
            meta = build["profiles"][profile]
            binary = (stage / meta["path"]).resolve(strict=True)
            binary.relative_to(stage)
            need(binary.stat().st_size == meta["bytes"] and digest_file(binary) == meta["sha256"], "Finalized GUI drift")
            need(meta["legacy"] == (profile == "legacy"), "Wrong GUI profile")
            guis[profile] = meta
        receipt["finalized_gui_profiles"] = {
            profile: {key: meta[key] for key in ("sha256", "bytes", "legacy")}
            for profile, meta in guis.items()}
        candidate_meta = {x["channel"]: x for x in packaged["assets"]}
        need(len(candidate_meta) == len(packaged["assets"]) == 3 and set(candidate_meta) == set(BASELINES), "Unexpected package channels")
        paths = {}
        for channel, (name, size, digest) in BASELINES.items():
            old = packaging / "baselines" / name
            need(old.stat().st_size == size and digest_file(old) == digest, "Public .33 baseline pin mismatch: " + channel)
            new_name = name.replace("1.0.33", "1.0.34")
            meta = candidate_meta[channel]
            need(meta["name"] == new_name, "Wrong final package filename")
            new = packaging / "artifacts" / new_name
            need(new.stat().st_size == meta["bytes"] and digest_file(new) == meta["sha256"], "Final package digest mismatch")
            paths[channel] = (old, new)
        sums = packaging / "artifacts/CATH-Wallet-1.0.34-Linux-SHA256SUMS.txt"
        expected_sums = {x["sha256"] + "  " + x["name"] for x in packaged["assets"]}
        need(set(sums.read_text().splitlines()) == expected_sums and len(sums.read_text().splitlines()) == 3, "Checksum file mismatch")
        # DEB: independently stream the two serialized data/control tar archives.
        old, new = paths["Ubuntu22"]
        before, _ = read_deb_tar(old, "--fsys-tarfile", work / "deb-old-data.log")
        after, _ = read_deb_tar(new, "--fsys-tarfile", work / "deb-new-data.log")
        receipt["checks"]["Ubuntu22"] = verify_gui_only(before, after, "opt/cath-wallet/bin/cath-wallet",
                                                       "opt/cath-wallet/bin/cath-wallet-rpc", guis["portable"])
        old_ctrl, old_text = read_deb_tar(old, "--ctrl-tarfile", work / "deb-old-control.log")
        new_ctrl, new_text = read_deb_tar(new, "--ctrl-tarfile", work / "deb-new-control.log")
        need(old_ctrl.keys() == new_ctrl.keys() and "control" in old_text, "DEB control inventory changed")
        expected_control, replacements = re.subn(rb"(?m)^Version: 1\.0\.33-1$", b"Version: 1.0.34-1", old_text["control"])
        need(replacements == 1 and new_text["control"] == expected_control, "DEB control changed beyond exact Version field")
        for name in old_ctrl:
            a, b = old_ctrl[name].copy(), new_ctrl[name].copy()
            if name == "control":
                for field in ("bytes", "sha256", "md5"):
                    a.pop(field, None)
                    b.pop(field, None)
            need(a == b, "DEB control metadata/other content changed: " + name)
        if "md5sums" in new_text:
            for line in new_text["md5sums"].decode().splitlines():
                digest, name = line.split(None, 1)
                name = safe_name(name.lstrip("*"))
                need(name in after and after[name].get("md5") == digest, "Stale DEB md5sums: " + name)
        receipt["checks"]["Ubuntu22"]["control_change"] = "Version only; all other control entries/metadata preserved"
        record_inventories("Ubuntu22", before, after)
        # Legacy: resolved tar header names must actually carry the new root.
        old, new = paths["Debian11"]
        with tarfile.open(old, "r:gz") as archive:
            first = archive.next()
            need(first is not None, "Empty Legacy archive")
            old_top = safe_name(first.name).split("/")[0]
        new_top = old_top.replace("1.0.33", "1.0.34")
        need(new_top != old_top, "Legacy root has no .33 version")
        with tarfile.open(old, "r:gz") as archive:
            before, _ = tar_inventory(archive, top=old_top)
        with tarfile.open(new, "r:gz") as archive:
            after, _ = tar_inventory(archive, top=new_top)
        receipt["checks"]["Debian11"] = verify_gui_only(before, after, "bin/cath-wallet", "bin/cath-wallet-rpc", guis["legacy"])
        receipt["checks"]["Debian11"]["serialized_root_directory"] = new_top
        record_inventories("Debian11", before, after)
        # AppImage: native tools read SquashFS, never execute either ELF prefix.
        old, new = paths["AppImage"]
        old_offset, old_prefix, old_elf_end, old_embedded = image_offset(old)
        new_offset, new_prefix, new_elf_end, new_embedded = image_offset(new)
        need((old_offset, old_elf_end) == (new_offset, new_elf_end), "AppImage runtime layout changed")
        need({k: (v["offset"], v["bytes"]) for k, v in old_embedded.items()} ==
             {k: (v["offset"], v["bytes"]) for k, v in new_embedded.items()}, "Reserved metadata layout changed")
        old_normalized = normalized_prefix(old, old_offset, old_embedded)
        new_normalized = normalized_prefix(new, new_offset, new_embedded)
        need(old_normalized == new_normalized, "Runtime prefix changed outside its MD5 field")
        old_digest, new_digest = legacy_type2_md5(old, old_embedded), legacy_type2_md5(new, new_embedded)
        need(old_digest == old_embedded[".digest_md5"]["stored_hex"], "Original .33 embedded digest does not validate")
        need(new_digest == new_embedded[".digest_md5"]["stored_hex"], "New .34 embedded digest is stale or invalid")
        before = unpack_image(old, "appimage-old", old_offset)
        after = unpack_image(new, "appimage-new", new_offset)
        receipt["checks"]["AppImage"] = verify_gui_only(before, after, "bin/cath-wallet", "bin/cath-wallet-rpc", guis["portable"])
        receipt["checks"]["AppImage"].update(
            runtime_prefix_bytes=old_offset, baseline_runtime_prefix_sha256=old_prefix,
            candidate_runtime_prefix_sha256=new_prefix, elf_file_extent=old_elf_end,
            runtime_prefix_changed_only_in_digest=True, runtime_code_unchanged=True,
            normalized_runtime_prefix_sha256=hashlib.sha256(old_normalized).hexdigest(),
            embedded_metadata=new_embedded, signature_and_update_metadata_empty=True,
            digest_md5={"offset": new_embedded[".digest_md5"]["offset"], "bytes": 16,
                        "old_stored": old_embedded[".digest_md5"]["stored_hex"], "old_calculated": old_digest,
                        "new_stored": new_embedded[".digest_md5"]["stored_hex"], "new_calculated": new_digest,
                        "old_valid": True, "new_valid": True, "algorithm_source": APPIMAGE_DIGEST_SOURCE})
        record_inventories("AppImage", before, after)
        receipt["assets"] = packaged["assets"]
        receipt["finalized_build_receipt_sha256"] = digest_file(build_path)
        receipt["package_receipt_sha256"] = digest_file(packaging / "package-receipt.json")
        receipt["status"] = "passed"
    except Exception as error:
        receipt["status"] = "failed"
        receipt["error"] = type(error).__name__ + ": " + str(error)
        raise
    finally:
        receipt["finished_utc"] = now()
        save()
    print(json.dumps(receipt, indent=2), flush=True)


if __name__ == "__main__":
    main()
