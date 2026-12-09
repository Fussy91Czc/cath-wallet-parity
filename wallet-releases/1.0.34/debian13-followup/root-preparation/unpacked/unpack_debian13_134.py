#!/usr/bin/env python3
"""Unpack authenticated Debian packages for isolated analysis; no maintainer scripts."""
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import tempfile
import urllib.request

SOURCE = Path('/home/sentinelx/lajkto-engine/cath-debian13-134-root-2e1c8xm3/trixie')
LISTS = SOURCE / 'var/lib/apt/lists'


def sha(path):
    with Path(path).open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def main():
    stage = Path(tempfile.mkdtemp(prefix='cath-debian13-134-analysis-root-', dir='/home/sentinelx/lajkto-engine'))
    stage.chmod(0o700)
    root = stage / 'root'
    root.mkdir()
    (stage / 'packages').mkdir()
    shutil.copyfile(__file__, stage / 'unpack_debian13_134.py')
    release = LISTS / 'deb.debian.org_debian_dists_trixie_Release'
    packages = LISTS / 'deb.debian.org_debian_dists_trixie_main_binary-amd64_Packages'
    signature = LISTS / 'deb.debian.org_debian_dists_trixie_Release.gpg'
    verifier = shutil.which('gpgv') or shutil.which('sqv')
    assert verifier, 'A real OpenPGP verifier is required'
    result = subprocess.run([verifier, '--keyring', '/usr/share/keyrings/debian-archive-keyring.gpg', str(signature), str(release)], capture_output=True, check=True, timeout=30)
    (stage / 'signature.log').write_bytes(result.stdout + result.stderr)
    sha_section = release.read_text().split('\nSHA256:\n', 1)[1].split('\nSHA512:', 1)[0]
    expected = next(line.split() for line in sha_section.splitlines() if line.split()[-1:] == ['main/binary-amd64/Packages'])
    assert sha(packages) == expected[0] and packages.stat().st_size == int(expected[1])
    index = {}
    for stanza in packages.read_text().split('\n\n'):
        fields = dict(line.split(': ', 1) for line in stanza.splitlines() if line and not line.startswith(' ') and ': ' in line)
        if 'Package' in fields and 'SHA256' in fields:
            index[fields['Package']] = fields
    selected = {path.name.split('_')[0]: path for path in (SOURCE / 'var/cache/apt/archives').glob('*.deb')}
    queue = ['strace', 'python3']
    extra = set()
    while queue:
        name = queue.pop()
        if name in selected or name in extra:
            continue
        entry = index[name]
        extra.add(name)
        for field in ('Depends', 'Pre-Depends'):
            for requirement in entry.get(field, '').split(','):
                if requirement.strip():
                    alternatives = [re.split(r'[ (:]', part.strip())[0] for part in requirement.split('|')]
                    choice = next((p for p in alternatives if p in selected), None) or next((p for p in alternatives if p in index), None)
                    assert choice is not None, requirement
                    queue.append(choice)
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    for name in sorted(extra):
        entry = index[name]
        assert int(entry['Size']) < 50 * 1024 * 1024
        target = stage / 'packages' / Path(entry['Filename']).name
        with opener.open('https://deb.debian.org/debian/' + entry['Filename'], timeout=45) as response:
            data = response.read(int(entry['Size']) + 1)
        assert len(data) == int(entry['Size']) and hashlib.sha256(data).hexdigest() == entry['SHA256']
        target.write_bytes(data)
        selected[name] = target
    inventory = []
    for name, package in sorted(selected.items()):
        entry = index[name]
        assert package.stat().st_size == int(entry['Size']) and sha(package) == entry['SHA256'], name
        inventory.append({'package': name, 'version': entry['Version'], 'bytes': package.stat().st_size, 'sha256': entry['SHA256']})
    print(json.dumps({'stage': str(stage), 'packages': len(inventory)}), flush=True)
    # Each destination parent must remain under the fresh root, including after
    # symlink resolution. Archive numeric owners cannot be mapped in this userns;
    # all files intentionally stay owned by the unprivileged preparing user.
    for name, package in sorted(selected.items()):
        payload = subprocess.run(['dpkg-deb', '--fsys-tarfile', str(package)], capture_output=True, check=True, timeout=60).stdout
        with tarfile.open(fileobj=io.BytesIO(payload)) as archive:
            for item in archive:
                assert not item.name.startswith('/') and '..' not in Path(item.name).parts
                target = root / item.name
                if item.name in ('.', './'):
                    continue
                target.parent.mkdir(parents=True, exist_ok=True)
                assert target.parent.resolve().is_relative_to(root)
                if item.isdir():
                    target.mkdir(exist_ok=True)
                    assert target.resolve().is_relative_to(root)
                    target.chmod(item.mode)
                else:
                    if target.is_symlink() or target.exists():
                        assert not target.is_dir()
                        target.unlink()
                    if item.issym():
                        target.symlink_to(item.linkname)
                    elif item.islnk():
                        source = root / item.linkname
                        assert source.resolve().is_relative_to(root) and source.is_file()
                        os.link(source, target)
                    elif item.isfile():
                        with target.open('xb') as f:
                            shutil.copyfileobj(archive.extractfile(item), f)
                        target.chmod(item.mode)
                    else:
                        raise RuntimeError('Unexpected device/FIFO in Debian package: ' + item.name)
    (stage / 'packages.json').write_text(json.dumps(inventory, indent=2) + '\n')
    receipt = {'schema': 'cath-debian13-134-unpacked-analysis-root-v1', 'status': 'prepared',
               'root': str(root), 'release_sha256': sha(release), 'packages_index_sha256': sha(packages),
               'packages_inventory_sha256': sha(stage / 'packages.json'), 'signature_log_sha256': sha(stage / 'signature.log'),
               'script_sha256': sha(__file__), 'package_count': len(inventory),
               'package_scripts_executed': False, 'cath_payload_executed': False,
               'host_packages_installed': False, 'host_security_changed': False,
               'clean_install_claimed': False, 'limitation': 'Unpacked authenticated Debian13 packages, not configured dpkg installation; numeric ownership intentionally remapped to preparing user.'}
    assert (root / 'usr/bin/strace').is_file() and (root / 'usr/bin/python3').is_symlink()
    (stage / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(json.dumps({'stage': str(stage), 'root': str(root), 'receipt_sha256': sha(stage / 'receipt.json')}))


if __name__ == '__main__':
    main()
