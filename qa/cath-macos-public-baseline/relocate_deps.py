#!/usr/bin/env python3
"""Relocate declared SDK dylibs, fail on any remaining external dependency. macOS QA only."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

MAGICS = {
    b"\xfe\xed\xfa\xce", b"\xce\xfa\xed\xfe", b"\xfe\xed\xfa\xcf", b"\xcf\xfa\xed\xfe",
    b"\xca\xfe\xba\xbe", b"\xbe\xba\xfe\xca", b"\xca\xfe\xba\xbf", b"\xbf\xba\xfe\xca",
}

def command(*args):
    return subprocess.check_output(args, text=True, stderr=subprocess.STDOUT)

def under(candidate, parent):
    try:
        candidate.resolve().relative_to(parent.resolve())
        return True
    except ValueError:
        return False

def system_dep(name):
    return name.startswith(("/usr/lib/", "/System/Library/"))

def deps(raw):
    return list(dict.fromkeys(re.findall(r"^\s+(.+?) \(compatibility version ", raw, re.MULTILINE)))

def rpaths(raw):
    return list(dict.fromkeys(re.findall(r"^\s+path (.+?) \(offset \d+\)", raw, re.MULTILINE)))

def replacement_for(binary, target):
    return "@loader_path/" + os.path.relpath(target, binary.parent)

def mach_files(bundle):
    for path in sorted(bundle.rglob("*")):
        if path.is_file() and not path.is_symlink():
            with path.open("rb") as f:
                if f.read(4) in MAGICS:
                    yield path

def find_payload(bundle, *paths):
    for p in paths:
        if under(p, bundle) and p.is_file():
            with p.open("rb") as f:
                if f.read(4) in MAGICS:
                    return p
    return None

def dylib_id(path, arch):
    ids = command("otool", "-arch", arch, "-D", str(path)).splitlines()
    return ids[1].strip() if len(ids) == 2 else None

def known_qt_sdk_quick_rpath(binary, rp, bundle, qt_root, arch):
    # The standalone Qt SDK locates sibling Qt libraries via a bounded
    # number of parent traversals. macdeployqt flattens Quick plugins, so
    # that path is stale after deployment. Match the exact source copy
    # by LC_UUID, its declared rpath, and its original destination.
    if qt_root is None or binary.parent != bundle / "Contents" / "PlugIns" / "quick":
        return False
    if not re.fullmatch(r"lib[A-Za-z0-9_]+plugin[.]dylib", binary.name):
        return False
    match = re.fullmatch(r"@loader_path/((?:[.][.]/){4,8})lib", rp)
    if not match:
        return False
    suffix = match.group(1) + "lib"
    uuid_pattern = r"^\s*uuid ([0-9A-Fa-f-]{36})\s*$"
    options = ("otool", "-arch", arch, "-l")
    found = re.findall(uuid_pattern, command(*options, str(binary)), re.MULTILINE)
    if len(found) != 1:
        return False
    qml = qt_root / "qml"
    lib = (qt_root / "lib").resolve(strict=True)
    for sdk in sorted(qml.rglob(binary.name)):
        if not sdk.is_file() or not under(sdk, qml) or (sdk.parent / suffix).resolve() != lib:
            continue
        load = command(*options, str(sdk))
        if rp in rpaths(load) and re.findall(uuid_pattern, load, re.MULTILINE) == found:
            return True
    return False

def relocate(bundle, arch, roots, qt_root=None):
    # macOS temp roots commonly arrive via /var -> /private/var;
    # every item in the audited set must use the same canonical root
    # as the strict-resolved dependency paths used in the final check.
    bundle = bundle.resolve(strict=True)
    frameworks = bundle / "Contents" / "Frameworks"
    executables = bundle / "Contents" / "MacOS"
    frameworks.mkdir(exist_ok=True)
    queue = list(mach_files(bundle))
    if not queue:
        raise ValueError("No Mach-O files found")
    verified = set()
    copied = {}
    while queue:
        path = queue.pop(0)
        if path in verified:
            continue
        command("lipo", str(path), "-verify_arch", arch)
        names = deps(command("otool", "-arch", arch, "-L", str(path)))
        image_id = dylib_id(path, arch)
        for name in names:
            if name == image_id:
                continue
            if system_dep(name):
                continue
            if name.startswith("@rpath/"):
                suffix = name.removeprefix("@rpath/")
                target = find_payload(bundle, frameworks / suffix, executables / suffix)
                if target is None:
                    raise ValueError(f"{path.relative_to(bundle)}: unresolved load path {name}")
                command("install_name_tool", "-change", name, replacement_for(path, target), str(path))
                continue
            if name.startswith("@"):
                continue
            p = Path(name)
            if not p.is_absolute() or not p.name.endswith(".dylib"):
                raise ValueError(f"{path.name}: unsupported load path {name}")
            source = p.resolve(strict=True)
            if not any(under(source, root) for root in roots):
                raise ValueError(f"{path.name}: non-pinned SDK dependency {name}")
            # Third-party frameworks must be embedded with their own layout by
            # macdeployqt; flatten only unambiguous ordinary dylibs.
            if ".framework/" in str(source):
                raise ValueError(f"Undeployed external framework {source}")
            target = frameworks / p.name
            if target.is_symlink():
                raise ValueError(f"Refusing symbolic-link destination {target.name}")
            if target.exists() and copied.get(p.name) != source:
                raise ValueError(f"Conflicting dylib basename {p.name}")
            if not target.exists():
                if not source.is_file() or source.stat().st_size > 200 * 1024 * 1024:
                    raise ValueError(f"Invalid source dylib {source}")
                shutil.copy2(source, target)
                copied[p.name] = source
                command("install_name_tool", "-id", "@rpath/" + p.name, str(target))
                queue.append(target)
            command("install_name_tool", "-change", name, replacement_for(path, target), str(path))
        for rp in rpaths(command("otool", "-arch", arch, "-l", str(path))):
            if rp.startswith(("@loader_path", "@executable_path")):
                resolved = (path.parent / rp.partition("/")[2]) if rp.startswith("@loader_path") else (executables / rp.partition("/")[2])
                if not under(resolved, bundle):
                    if not known_qt_sdk_quick_rpath(path, rp, bundle, qt_root, arch):
                        raise ValueError(f"{path.relative_to(bundle)}: RPATH escapes bundle: {rp}")
                    print(f"Removing Qt SDK RPATH from {path.relative_to(bundle)}: {rp}")
                    command("install_name_tool", "-delete_rpath", rp, str(path))
            elif Path(rp).is_absolute() and any(under(Path(rp), root) for root in roots):
                command("install_name_tool", "-delete_rpath", rp, str(path))
            elif not system_dep(rp):
                raise ValueError(f"Unsupported RPATH {rp}")
        verified.add(path)

    # Reaudit with no implicit inherited @rpath and no escape exceptions.
    for path in sorted(verified):
        for rp in rpaths(command("otool", "-arch", arch, "-l", str(path))):
            if rp.startswith("@loader_path/"):
                destination = path.parent / rp.removeprefix("@loader_path/")
            elif rp.startswith("@executable_path/"):
                destination = executables / rp.removeprefix("@executable_path/")
            elif system_dep(rp):
                continue
            else:
                raise ValueError(f"{path.relative_to(bundle)}: residual RPATH {rp}")
            if not under(destination, bundle):
                raise ValueError(f"{path.relative_to(bundle)}: residual escaping RPATH {rp}")
        image_id = dylib_id(path, arch)
        for name in deps(command("otool", "-arch", arch, "-L", str(path))):
            if system_dep(name) or name == image_id:
                continue
            if name.startswith("@loader_path/"):
                target = path.parent / name.removeprefix("@loader_path/")
            elif name.startswith("@executable_path/"):
                target = executables / name.removeprefix("@executable_path/")
            else:
                raise ValueError(f"{path.relative_to(bundle)}: residual load path {name}")
            if find_payload(bundle, target) is None or target.resolve() not in verified:
                raise ValueError(f"{path.relative_to(bundle)}: unresolved load path {name}")
    print(f"Audited {len(verified)} Mach-O objects ({arch}); relocated {len(copied)} SDK dylibs.")

if __name__ == "__main__":
    try:
        if len(sys.argv) != 5 or sys.argv[2] not in ("arm64", "x86_64"):
            raise ValueError("Usage: relocate-deps.py <bundle> <arch> <brew-prefix> <Qt-prefix>")
        relocate(Path(sys.argv[1]).resolve(strict=True), sys.argv[2],
                 [Path(p).resolve(strict=True) for p in sys.argv[3:]],
                 Path(sys.argv[4]).resolve(strict=True))
    except (ValueError, OSError, subprocess.SubprocessError) as err:
        print(f"Mach-O QA audit failed: {err}", file=sys.stderr)
        raise SystemExit(1)
