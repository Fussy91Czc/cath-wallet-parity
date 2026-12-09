#!/usr/bin/env python3
"""Create held Debian13 candidates as data; never execute any CATH payload."""
import copy
import hashlib
import io
import json
import lzma
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile

BASE = Path('/mnt/d/LajkTo/Dev/CATH-PQ-1.2.0-4657/CATH-Wallet-1.0.31-Linux-Official-prep.fLc7i4/CATH-Wallet-1.0.31-Debian13-amd64.deb')
GUI = Path('/home/sentinelx/lajkto-engine/cath114-multiplatform/bullseye-rootfs/work/cath134-4snc1cz3/build-portable/cath-wallet')
RPC = Path('/home/sentinelx/lajkto-engine/cath-debian13-rebuild-lkn3czvg/build-a/bin/cath-wallet-rpc-regtest')
PINS = [(BASE, 8609568, 'd1101ff63e52013a235faa6134f7f30bbd8aedf4e1fbc487aba29cd47796d91b'),
        (GUI, 13922200, 'd8f1cd73288823f8c20f2f2a8cb5d2f127859d65c8391592054a50e89d422ec7'),
        (RPC, 18569864, 'ee2e0b7fc985c92b16c2a940da1da6be7e8744145039a6c8e7ac7eadf75e58ba')]
GUI_MEMBER = './opt/cath-wallet/bin/cath-wallet'
RPC_MEMBER = './opt/cath-wallet/bin/cath-wallet-rpc'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def read_tar(package, control=False):
    return subprocess.run(['dpkg-deb', '--ctrl-tarfile' if control else '--fsys-tarfile', str(package)],
                          capture_output=True, check=True, timeout=60).stdout


def transform(data, replacements):
    output = io.BytesIO()
    seen = set()
    with tarfile.open(fileobj=io.BytesIO(data)) as original, tarfile.open(fileobj=output, mode='w', format=tarfile.PAX_FORMAT) as result:
        for item in original:
            assert item.name not in seen and not item.name.startswith('/') and '..' not in Path(item.name).parts
            seen.add(item.name)
            entry = copy.copy(item)
            body = original.extractfile(item).read() if item.isfile() else None
            if item.name in replacements:
                assert item.isfile()
                body = replacements[item.name]
                entry.size = len(body)
            result.addfile(entry, io.BytesIO(body) if body is not None else None)
    assert replacements.keys() <= seen
    return output.getvalue()


def inventory(data):
    entries = []
    with tarfile.open(fileobj=io.BytesIO(data)) as archive:
        for item in archive:
            entry = {key: getattr(item, key) for key in ('name', 'mode', 'uid', 'gid', 'size', 'mtime', 'linkname', 'uname', 'gname', 'devmajor', 'devminor', 'pax_headers')}
            entry['type'] = item.type.decode()
            if item.isfile():
                entry['sha256'] = sha(archive.extractfile(item).read())
            entries.append(entry)
    return entries


def ar_write(path, control, payload):
    with path.open('xb') as output:
        output.write(b'!<arch>\n')
        for name, body in [('debian-binary', b'2.0\n'), ('control.tar.xz', lzma.compress(control, preset=6)), ('data.tar.xz', lzma.compress(payload, preset=6))]:
            header = f'{name + "/":<16}{0:<12}{0:<6}{0:<6}{"100644":<8}{len(body):<10}`\n'.encode()
            assert len(header) == 60
            output.write(header)
            output.write(body)
            if len(body) % 2:
                output.write(b'\n')


def main():
    for path, size, digest in PINS:
        assert path.stat().st_size == size and sha(path.read_bytes()) == digest
    stage = Path(tempfile.mkdtemp(prefix='cath-debian13-134-packages-', dir='/home/sentinelx/lajkto-engine'))
    stage.chmod(0o700)
    shutil.copyfile(__file__, stage / 'package_debian13_134.py')
    data, control = read_tar(BASE), read_tar(BASE, True)
    old_inventory = inventory(data)
    with tarfile.open(fileobj=io.BytesIO(control)) as archive:
        assert [x.name for x in archive] == ['.', './control']
        old_control = archive.extractfile('./control').read()
    assert old_control.count(b'Version: 1.0.31-1\n') == 1
    new_control = old_control.replace(b'Version: 1.0.31-1\n', b'Version: 1.0.34-1\n')
    (stage / 'baseline-inventory.json').write_text(json.dumps(old_inventory, indent=2) + '\n')
    receipt = {'schema': 'cath-debian13-134-static-package-v1', 'status': 'running', 'release_hold': True,
               'antivirus_clearance_claimed': False, 'payload_executed': False, 'original_rpc_written_to_filesystem': False,
               'gui_source_commit': '0216ee347155699b2cfe88f0766c66857ae84d78',
               'native_source_commit': '8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03',
               'script_sha256': sha(Path(__file__).read_bytes()),
               'inputs': [{'name': p.name, 'bytes': n, 'sha256': h} for p,n,h in PINS], 'packages': []}
    for filename, replacements, replacement_control, purpose in [
        ('CATH-Wallet-1.0.34-Debian13-amd64.deb', {GUI_MEMBER: GUI.read_bytes(), RPC_MEMBER: RPC.read_bytes()},
         transform(control, {'./control': new_control}), 'held candidate'),
        ('CATH-Wallet-1.0.31-Debian13-amd64-QA-rebuilt-rpc.deb', {RPC_MEMBER: RPC.read_bytes()}, control,
         'private QA fixture: public .31 GUI with rebuilt RPC substituted before any execution')]:
        path = stage / filename
        ar_write(path, replacement_control, transform(data, replacements))
        actual_inventory = inventory(read_tar(path))
        assert len(actual_inventory) == len(old_inventory)
        changed = []
        for before, after in zip(old_inventory, actual_inventory):
            assert before['name'] == after['name']
            if before != after:
                changed.append(before['name'])
                assert before['name'] in replacements
                assert {k:v for k,v in before.items() if k not in ('sha256', 'size')} == {k:v for k,v in after.items() if k not in ('sha256', 'size')}
                assert after['sha256'] == sha(replacements[before['name']]) and after['size'] == len(replacements[before['name']])
        assert set(changed) == replacements.keys()
        assert inventory(read_tar(path, True)) == inventory(replacement_control)
        inv_path = stage / (filename + '.inventory.json')
        inv_path.write_text(json.dumps(actual_inventory, indent=2) + '\n')
        receipt['packages'].append({'name': filename, 'bytes': path.stat().st_size, 'sha256': sha(path.read_bytes()),
                                    'purpose': purpose, 'changed_payload_paths': changed, 'metadata_and_other_payloads_preserved': True,
                                    'control_change': 'Version only' if replacements.keys() == {GUI_MEMBER, RPC_MEMBER} else 'unchanged',
                                    'inventory': {'name': inv_path.name, 'sha256': sha(inv_path.read_bytes())}})
    for label, path in [('gui', GUI), ('rpc', RPC)]:
        result = subprocess.run(['readelf', '-d', str(path)], capture_output=True, check=True, timeout=30)
        (stage / (label + '-dynamic.txt')).write_bytes(result.stdout)
    receipt['status'] = 'static_checks_passed_runtime_not_qualified'
    (stage / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(json.dumps({'stage': str(stage), 'receipt_sha256': sha((stage / 'receipt.json').read_bytes()), 'packages': receipt['packages']}))


if __name__ == '__main__':
    main()
