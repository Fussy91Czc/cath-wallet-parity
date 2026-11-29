#!/usr/bin/env python3
"""Package the Debian 11 x86_64 builds from a Debian 11 userland."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess

CATH = "https://lajkto.eu/cath/downloads/CATH-1.0.0-rc1-source.zip"
QT = "https://download.qt.io/archive/qt/6.7/6.7.3/single/qt-everywhere-src-6.7.3.tar.xz"
CORE = re.compile(r"^(?:ld-linux-x86-64|lib(?:c|m|pthread|dl|rt|resolv|util|nss_[a-z]+|stdc\+\+|gcc_s))\.so\.")


def copy(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, target)


def installed_package(library):
    for path in (library, library.resolve()):
        result = subprocess.run(["dpkg-query", "-S", str(path)], text=True, capture_output=True)
        if result.returncode == 0:
            package = result.stdout.split(": ", 1)[0]
            fields = subprocess.check_output(["dpkg-query", "-W", "-f",
                "${Package}\n${Version}\n${source:Package}\n", package], text=True)
            return dict(zip(("Package", "Version", "Source"), fields.splitlines()))
    raise SystemExit(f"Missing Debian package attribution for {library.name}")


def bundle(args):
    if subprocess.check_output(["getconf", "GNU_LIBC_VERSION"], text=True).strip() != "glibc 2.31":
        raise SystemExit("Package from Debian 11 with glibc 2.31")
    target = args.output.resolve()
    target.mkdir()
    repo = Path(__file__).resolve().parents[2]
    lib = target / "lib"
    notices = target / "licenses"
    for source, name in ((args.wallet, "cath-wallet"), (args.engine, "cath-wallet-rpc")):
        copy(source, target / "bin" / name)
        subprocess.run(["strip", "--strip-debug", str(target / "bin" / name)], check=True)
    launcher = target / "run-cath-wallet.sh"
    copy(Path(__file__).with_name(launcher.name), launcher)
    launcher.chmod(0o755)
    (target / "bin" / "qt.conf").write_text("[Paths]\nPrefix=..\nPlugins=plugins\nQmlImports=qml\n")
    for subtree in ("QtQml", "QtQuick"):
        shutil.copytree(args.qt / "qml" / subtree, target / "qml" / subtree)
    for plugin in (
        "platforms/libqxcb.so", "platforms/libqoffscreen.so", "multimedia/libgstreamermediaplugin.so",
        "imageformats/libqjpeg.so", "imageformats/libqsvg.so", "tls/libqopensslbackend.so",
        "tls/libqcertonlybackend.so",
    ):
        copy(args.qt / "plugins" / plugin, target / "plugins" / plugin)
    for library in ("libssl.so.3", "libcrypto.so.3"):
        copy(args.openssl / library, lib / library)
    env = {"LD_LIBRARY_PATH": str(args.qt / "lib") + ":" + str(lib), "PATH": "/usr/bin:/bin"}
    libraries = {}
    inputs = [*sorted((target / "bin").glob("cath-*")), *sorted(target.rglob("*.so"))]
    for binary in inputs:
        with binary.open("rb") as stream:
            if stream.read(4) != b"\x7fELF":
                continue
        linked = subprocess.check_output(["ldd", str(binary)], text=True, env=env)
        missing = re.findall(r"^\s*(\S+)\s+=> not found", linked, re.M)
        if missing:
            raise SystemExit(f"Missing dependencies for {binary.name}: {', '.join(sorted(set(missing)))}")
        for name, resolved in re.findall(r"^\s*(\S+)\s+=>\s+(\S+)\s", linked, re.M):
            if not CORE.match(name) and (lib / name).as_posix() != resolved:
                libraries[name] = Path(resolved)
    for name, source in libraries.items():
        copy(source, lib / name)
    for relative in ("LICENSE", "LICENSE-UPSTREAM.txt", "LICENSES.md", "wallet/android/vendor/randomx/LICENSE"):
        source = repo / relative
        name = "RandomX.txt" if "randomx/" in relative else source.name
        copy(source, notices / name)
    copy(args.openssl_notice, notices / "OpenSSL-3.0.txt")
    copy(args.icu_notice, notices / "ICU.txt")
    for name in ("GPL-3", "LGPL-3", "GPL-2", "LGPL-2.1"):
        copy(Path("/usr/share/common-licenses") / name, notices / name)
    packages = {}
    for archive in sorted(args.debs.glob("*.deb")):
        content = subprocess.Popen(["dpkg-deb", "--fsys-tarfile", str(archive)], stdout=subprocess.PIPE)
        try:
            members = subprocess.check_output(["tar", "-tf", "-"], stdin=content.stdout, text=True)
        finally:
            content.stdout.close()
            if content.wait() != 0:
                raise SystemExit(f"Unable to read package {archive.name}")
        for line in members.splitlines():
            name = Path(line).name
            if name not in libraries or not (line.startswith("./lib/") or line.startswith("./usr/lib/")):
                continue
            original = libraries[name]
            if (Path("/") / line).resolve() != original.resolve():
                continue
            fields = subprocess.check_output(
                ["dpkg-deb", "-f", str(archive), "Package", "Version", "Source"], text=True)
            info = dict(field.split(": ", 1) for field in fields.strip().splitlines())
            packages[name] = info
    source_lines = [f"CATH wallet engine: {CATH}", f"Qt 6.7.3 (LGPLv3): {QT}",
                    "OpenSSL 3.0.22: https://github.com/openssl/openssl/tree/openssl-3.0.22",
                    "ICU 73.2: https://github.com/unicode-org/icu/tree/release-73-2", ""]
    claimed = set()
    for name, original in sorted(libraries.items()):
        if original.is_relative_to(args.qt.resolve()):
            continue
        info = packages.get(name) or installed_package(original)
        package = info["Package"]
        if package not in claimed:
            notice = Path("/usr/share/doc") / package / "copyright"
            copy(notice, notices / f"debian-{package}.txt")
            source_package = info.get("Source", package).split()[0]
            source_lines.append(f"{package} {info['Version']}: https://snapshot.debian.org/package/{source_package}/")
            claimed.add(package)
    (notices / "SOURCES.txt").write_text("\n".join(source_lines) + "\n")
    copy(Path(__file__).with_name("README.md"), target / "README.md")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("wallet", "engine", "qt", "openssl", "openssl-notice", "icu-notice", "debs", "output"):
        parser.add_argument("--" + name, required=True, type=Path)
    bundle(parser.parse_args())


if __name__ == "__main__":
    main()
