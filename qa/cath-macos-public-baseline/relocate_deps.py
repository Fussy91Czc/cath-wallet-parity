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

def relocate(bundle, arch, roots):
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
        names = deps(command("otool", "-L", str(path)))
        image_id = None
        if path.name.endswith(".dylib"):
            ids = command("otool", "-D", str(path)).splitlines()
            if len(ids) == 2:
                image_id = ids[1].strip()
        for name in names:
            if name == image_id:
                continue
            if system_dep(name):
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
        for rp in rpaths(command("otool", "-l", str(path))):
            if rp.startswith(("@loader_path", "@executable_path")):
                resolved = (path.parent / rp.partition("/")[2]) if rp.startswith("@loader_path") else (executables / rp.partition("/")[2])
                if not under(resolved, bundle):
                    raise ValueError(f"RPATH escapes bundle: {rp}")
            elif Path(rp).is_absolute() and any(under(Path(rp), root) for root in roots):
                command("install_name_tool", "-delete_rpath", rp, str(path))
            elif not system_dep(rp):
                raise ValueError(f"Unsupported RPATH {rp}")
        verified.add(path)

    # Reaudit the edited load commands. @rpath uses deployed Frameworks (Qt's
    # macdeployqt adds this to the main executable) or the executable's own dir.
    for path in sorted(verified):
        names = deps(command("otool", "-L", str(path)))
        for name in names:
            if system_dep(name):
                continue
            candidates = []
            if name.startswith("@loader_path/"):
                candidates = [path.parent / name.removeprefix("@loader_path/")]
            elif name.startswith("@executable_path/"):
                candidates = [executables / name.removeprefix("@executable_path/")]
            elif name.startswith("@rpath/"):
                rel = name.removeprefix("@rpath/")
                candidates = [frameworks / rel, executables / rel]
            if not any(p.is_file() and under(p, bundle) for p in candidates):
                raise ValueError(f"{path.name}: unresolved load path {name}")
    print(f"Audited {len(verified)} Mach-O objects ({arch}); relocated {len(copied)} SDK dylibs.")

if __name__ == "__main__":
    try:
        if len(sys.argv) != 5 or sys.argv[2] not in ("arm64", "x86_64"):
            raise ValueError("Usage: relocate-deps.py <bundle> <arch> <brew-prefix> <Qt-prefix>")
        relocate(Path(sys.argv[1]).resolve(strict=True), sys.argv[2],
                 [Path(p).resolve(strict=True) for p in sys.argv[3:]])
    except (ValueError, OSError, subprocess.SubprocessError) as err:
        print(f"Mach-O QA audit failed: {err}", file=sys.stderr)
        raise SystemExit(1)
