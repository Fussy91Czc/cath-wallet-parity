#!/usr/bin/env python3
"""Mirror reviewed, immutable wallet artifacts from the official download host."""
import argparse
import hashlib
import json
import re
import shutil
import subprocess
import tempfile
import urllib.parse
import urllib.request
from pathlib import Path


def allowed_url(value, coin):
    u = urllib.parse.urlsplit(value)
    prefix = '/' + coin.lower() + '/downloads/'
    if (u.scheme != 'https' or u.hostname != 'lajkto.eu'
            or u.port not in (None, 443) or u.username or u.password
            or u.query or u.fragment or not u.path.startswith(prefix)
            or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._-]*', u.path[len(prefix):])):
        raise ValueError('Unapproved artifact URL')
    return value


class RestrictedRedirect(urllib.request.HTTPRedirectHandler):
    def __init__(self, coin):
        self.coin = coin

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        allowed_url(newurl, self.coin)
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def sha256(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def verify(manifest_path, output):
    m = json.loads(manifest_path.read_text())
    if m.get('schema') != 'lajkto-wallet-release-v1' or m.get('coin') not in ('CATH', 'LKCT'):
        raise ValueError('Invalid release schema or coin')
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._-]{1,70}', m.get('tag', '')):
        raise ValueError('Invalid release tag')
    assets = m.get('assets', [])
    if not 3 <= len(assets) <= 30 or len({a['name'] for a in assets}) != len(assets):
        raise ValueError('Invalid or duplicate assets')
    output.mkdir(parents=True, exist_ok=True)
    opener = urllib.request.build_opener(RestrictedRedirect(m['coin']))
    for a in assets:
        name, size, expected = a['name'], a['bytes'], a['sha256']
        if m['coin'] == 'LKCT' and 'source' in name.lower():
            raise ValueError('LKCT internal source archives are outside the public release scope')
        if (not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._-]*', name)
                or not name.startswith(m['coin'] + '-') or 'unsigned' in name.lower()
                or type(size) is not int or not 1 <= size <= 536870912
                or not re.fullmatch(r'[0-9a-f]{64}', expected)):
            raise ValueError('Invalid artifact metadata')
        url = allowed_url('https://lajkto.eu/' + m['coin'].lower() + '/downloads/' + name, m['coin'])
        dst = output / name
        if dst.exists():
            if dst.stat().st_size != size or sha256(dst) != expected:
                raise ValueError('Existing local artifact differs: ' + name)
            continue
        with tempfile.NamedTemporaryFile(dir=output, delete=False) as f:
            temp = Path(f.name)
            try:
                with opener.open(urllib.request.Request(url, headers={'User-Agent': 'Lajkto-Release-Mirror/1'}), timeout=90) as response:
                    received = 0
                    while chunk := response.read(1024 * 1024):
                        received += len(chunk)
                        if received > size:
                            raise ValueError('Artifact exceeds reviewed size')
                        f.write(chunk)
                f.flush()
                if received != size or sha256(temp) != expected:
                    raise ValueError('Artifact size or SHA256 mismatch: ' + name)
                temp.replace(dst)
            finally:
                if temp.exists():
                    temp.unlink()
    (output / 'SHA256SUMS.txt').write_text(''.join(a['sha256'] + '  ' + a['name'] + '\n' for a in assets))
    shutil.copyfile(manifest_path, output / 'release-manifest.json')
    return m


def publish(m, output, notes, commit):
    # Existing artifacts are immutable. Re-running can only add missing artifacts
    # with reviewed names, and never replace bytes from an earlier publication.
    check = subprocess.run(['gh', 'release', 'view', m['tag'], '--json', 'tagName'], capture_output=True)
    if check.returncode == 0:
        with tempfile.TemporaryDirectory() as temp:
            old = Path(temp)
            subprocess.run(['gh', 'release', 'download', m['tag'], '--dir', str(old)], check=True)
            missing = []
            for p in sorted(output.iterdir()):
                previous = old / p.name
                if previous.exists():
                    if sha256(previous) != sha256(p):
                        raise ValueError('Refusing to overwrite published asset: ' + p.name)
                else:
                    missing.append(str(p))
            if missing:
                subprocess.run(['gh', 'release', 'upload', m['tag'], *missing], check=True)
    else:
        subprocess.run(['gh', 'release', 'create', m['tag'], *map(str, sorted(output.iterdir())),
                        '--target', commit, '--title', m['title'], '--notes-file', str(notes), '--latest'], check=True)


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('--manifest', type=Path, default=Path('wallet-releases/current.json'))
    p.add_argument('--output', type=Path, default=Path('verified-wallet'))
    p.add_argument('--notes', type=Path, default=Path('wallet-releases/RELEASE-NOTES.md'))
    p.add_argument('--publish', action='store_true')
    p.add_argument('--commit')
    args = p.parse_args()
    manifest = verify(args.manifest, args.output)
    if args.publish:
        if not args.commit or not re.fullmatch(r'[0-9a-f]{40}', args.commit):
            p.error('Publishing requires an exact commit SHA')
        publish(manifest, args.output, args.notes, args.commit)
    print(json.dumps({'tag': manifest['tag'], 'verified_assets': len(manifest['assets']), 'published': args.publish}))
