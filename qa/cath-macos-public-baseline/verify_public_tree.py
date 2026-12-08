import hashlib, pathlib, stat, sys, zipfile
archive, unpacked = sys.argv[1:]
base = pathlib.Path(unpacked)
prefix = 'wallet/android/'
expected = {}
with zipfile.ZipFile(archive) as z:
    for m in z.infolist():
        if not m.filename.startswith(prefix) or m.is_dir():
            continue
        rel = m.filename[len(prefix):]
        if not rel or '..' in pathlib.PurePosixPath(rel).parts or rel in expected or stat.S_ISLNK(m.external_attr >> 16):
            raise SystemExit('Unsafe or duplicate path in wallet archive')
        expected[rel] = hashlib.sha256(z.read(m)).digest()
local = {}
for path in base.rglob('*'):
    if path.is_symlink():
        raise SystemExit('Extracted wallet contains unexpected symlinks')
    if path.is_file():
        local[path.relative_to(base).as_posix()] = hashlib.sha256(path.read_bytes()).digest()
if not expected or local != expected:
    raise SystemExit('Extracted wallet differs from verified release archive')
print(f'Verified {len(expected)} wallet files from the exact published archive')
