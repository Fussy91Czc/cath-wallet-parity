#!/usr/bin/env python3
"""One offline, bounded synthetic-wallet observation. NOT release qualification.

Run inside the root prepared by unpack_debian13_134.py. Raw traces contain only
synthetic wallet data but remain private; the public receipt contains hashes.
"""
import argparse
import hashlib
import http.client
import json
import os
from pathlib import Path
import resource
import secrets
import shutil
import signal
import subprocess
import tempfile
import time
import urllib.error
import urllib.request

RPC = Path('/home/sentinelx/lajkto-engine/cath-debian13-rebuild-lkn3czvg/build-a/bin/cath-wallet-rpc-regtest')
RPC_SHA = 'ee2e0b7fc985c92b16c2a940da1da6be7e8744145039a6c8e7ac7eadf75e58ba'


def sha(path):
    with Path(path).open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def inside():
    out, work = Path('/qa-out'), Path('/work')
    record = {'schema': 'cath-debian13-rpc-offline-observation-v1', 'status': 'running',
              'rpc_sha256': RPC_SHA, 'antivirus_finding_unresolved': True,
              'release_clearance': False, 'synthetic_wallet_only': True,
              'full_gui_upgrade_verified': False, 'raw_traces_public': False}
    result_path = out / 'observation.json'
    def save():
        result_path.write_text(json.dumps(record, indent=2) + '\n')
    process = None
    try:
        assert sha('/opt/cath-wallet-rpc') == RPC_SHA
        record['namespaces'] = {name: os.readlink('/proc/self/ns/' + name) for name in ('user', 'mnt', 'pid', 'net', 'ipc', 'uts')}
        host_namespaces = json.loads(Path('/expected-host-namespaces.json').read_text())
        assert all(record['namespaces'][name] != value for name, value in host_namespaces.items())
        status = Path('/proc/self/status').read_text()
        for field in ('CapInh', 'CapPrm', 'CapEff', 'CapBnd', 'CapAmb'):
            assert int(next(line.split()[1] for line in status.splitlines() if line.startswith(field + ':')), 16) == 0
        assert 'NoNewPrivs:\t1' in status
        fds = {}
        for name in os.listdir('/proc/self/fd'):
            try:
                fds[name] = os.readlink('/proc/self/fd/' + name)
            except FileNotFoundError:
                pass
        assert all(int(fd) <= 2 for fd in fds), fds
        record['inherited_fds'] = fds
        interfaces = [line.split(':', 1)[0].strip() for line in Path('/proc/net/dev').read_text().splitlines() if ':' in line]
        assert interfaces == ['lo']
        assert len(Path('/proc/net/route').read_text().splitlines()) == 1
        record['interfaces'] = interfaces
        record['ipv4_routes'] = []
        record['ipv6_routes'] = Path('/proc/net/ipv6_route').read_text().splitlines()
        assert not Path('/.oldroot/proc').exists() and not Path('/mnt/d').exists()
        root_mount = next(line.split() for line in Path('/proc/self/mountinfo').read_text().splitlines() if line.split()[4] == '/')
        assert 'ro' in root_mount[5].split(',')
        (out / 'mountinfo.txt').write_text(Path('/proc/self/mountinfo').read_text())
        record['read_only_root'] = True
        record['caps_dropped'] = True
        record['no_new_privileges'] = True
        limits = {resource.RLIMIT_AS: 2 * 1024**3, resource.RLIMIT_CPU: 120,
                  resource.RLIMIT_FSIZE: 64 * 1024**2, resource.RLIMIT_NOFILE: 128,
                  resource.RLIMIT_NPROC: 256, resource.RLIMIT_CORE: 0}
        for key, value in limits.items():
            resource.setrlimit(key, (value, value))
        cpus = sorted(os.sched_getaffinity(0))[:2]
        os.sched_setaffinity(0, cpus)
        record['limits'] = {'address_space_bytes': 2 * 1024**3, 'cpu_seconds_per_process': 120,
                            'file_bytes': 64 * 1024**2, 'file_descriptors': 128, 'process_limit': 256,
                            'cpu_affinity': cpus, 'outer_wall_seconds': 120}
        (work / 'wallets').mkdir(mode=0o700)
        command = ['/usr/bin/strace', '-ff', '--kill-on-exit', '-ttt', '-T', '-s', '128', '-yy',
                   '-e', 'trace=%process,%network,%file,write,pwrite64,writev,pwritev,fsync,fdatasync,ftruncate',
                   '-o', '/qa-out/private-trace', '/opt/cath-wallet-rpc', '--wallet-dir', '/work/wallets',
                   '--rpc-bind-port', '18083', '--daemon-address', '127.0.0.1:18081',
                   '--rpc-ssl', 'disabled', '--daemon-ssl', 'disabled', '--no-initial-sync',
                   '--max-concurrency', '2', '--log-file', '/work/rpc.log', '--log-level', '1']
        record['command'] = command
        save()
        with (out / 'private-process.log').open('xb') as log:
            process = subprocess.Popen(command, cwd=work, env={'PATH': '/usr/bin:/bin', 'LC_ALL': 'C.UTF-8', 'TMPDIR': '/tmp'},
                                       stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT, close_fds=True)
            login_path = work / 'monero-wallet-rpc.18083.login'
            for attempt in range(100):
                if login_path.exists() and login_path.stat().st_size:
                    break
                assert process.poll() is None, 'RPC/strace exited before login'
                time.sleep(0.1)
            assert login_path.exists()
            login = login_path.read_text().strip().split(':', 1)
            assert len(login) == 2 and len(login[1]) >= 12
            assert login_path.stat().st_mode & 0o777 == 0o400
            record['login_mode'] = '0400'
            url = 'http://127.0.0.1:18083/json_rpc'
            plain = urllib.request.build_opener(urllib.request.ProxyHandler({}))
            query = json.dumps({'jsonrpc': '2.0', 'id': 'qa', 'method': 'get_version', 'params': {}}).encode()
            for attempt in range(50):
                try:
                    with plain.open(urllib.request.Request(url, data=query, headers={'Content-Type': 'application/json'}), timeout=1) as response:
                        raise AssertionError('Unauthenticated request accepted: ' + str(response.status))
                except urllib.error.HTTPError as error:
                    assert error.code == 401
                    record['unauthenticated_status'] = 401
                    break
                except urllib.error.URLError:
                    assert attempt < 49
                    time.sleep(0.1)
            def call(method, params=None):
                body = json.dumps({'jsonrpc': '2.0', 'id': 'qa', 'method': method, 'params': params or {}}).encode()
                # The native server's nonce belongs to its HTTP connection.
                # Keep the challenge and authenticated POST on the same socket;
                # urllib's reconnecting Digest handler cannot satisfy that nonce.
                connection = http.client.HTTPConnection('127.0.0.1', 18083, timeout=25)
                try:
                    connection.request('POST', '/json_rpc', body, {'Content-Type': 'application/json'})
                    response = connection.getresponse()
                    challenge = next(value for key, value in response.getheaders() if key.lower() == 'www-authenticate' and value.startswith('Digest '))
                    assert response.status == 401
                    response.read()
                    fields = urllib.request.parse_keqv_list(urllib.request.parse_http_list(challenge.removeprefix('Digest ')))
                    algorithm = fields.get('algorithm', 'MD5')
                    assert algorithm in ('MD5', 'MD5-sess', 'SHA-256', 'SHA-256-sess')
                    assert 'auth' in fields['qop'].split(',')
                    def h(value):
                        return hashlib.new('sha256' if algorithm.startswith('SHA-256') else 'md5', value.encode()).hexdigest()
                    cnonce, nc = secrets.token_hex(16), '00000001'
                    ha1 = h(login[0] + ':' + fields['realm'] + ':' + login[1])
                    if algorithm.endswith('-sess'):
                        ha1 = h(ha1 + ':' + fields['nonce'] + ':' + cnonce)
                    answer = h(ha1 + ':' + fields['nonce'] + ':' + nc + ':' + cnonce + ':auth:' + h('POST:/json_rpc'))
                    auth_fields = {'username': login[0], 'realm': fields['realm'], 'nonce': fields['nonce'],
                                   'uri': '/json_rpc', 'response': answer, 'cnonce': cnonce}
                    if 'opaque' in fields:
                        auth_fields['opaque'] = fields['opaque']
                    authorization = 'Digest ' + ', '.join(key + '=' + json.dumps(value) for key, value in auth_fields.items())
                    authorization += ', algorithm=' + algorithm + ', qop=auth, nc=' + nc
                    connection.request('POST', '/json_rpc', body, {'Content-Type': 'application/json', 'Authorization': authorization})
                    response = connection.getresponse()
                    assert response.status == 200, 'Authenticated RPC HTTP status ' + str(response.status)
                    value = json.loads(response.read())
                finally:
                    connection.close()
                assert 'result' in value and 'error' not in value, {'method': method, 'error': value.get('error')}
                return value['result']
            record['authentication_client'] = 'Digest challenge and authenticated request on the same HTTP connection'
            record['rpc_version'] = call('get_version')
            observations = []
            def observe(phase):
                for tick in range(10):
                    sample = {'phase': phase, 'tick': tick, 'processes': []}
                    for directory in Path('/proc').iterdir():
                        if directory.name.isdigit():
                            try:
                                parts = (directory / 'stat').read_text().split()
                                sample['processes'].append({'pid': int(directory.name), 'comm': (directory / 'comm').read_text().strip(),
                                                           'user_ticks': int(parts[13]), 'system_ticks': int(parts[14]),
                                                           'threads': int(parts[19])})
                            except (FileNotFoundError, ProcessLookupError):
                                pass
                    observations.append(sample)
                    time.sleep(1)
            observe('idle_without_wallet')
            password = secrets.token_urlsafe(32)
            call('create_wallet', {'filename': 'synthetic', 'password': password, 'language': 'English'})
            call('auto_refresh', {'enable': False})
            address = call('get_address')['address']
            balance = call('get_balance')
            assert balance['balance'] == 0 and balance['unlocked_balance'] == 0
            call('store')
            call('close_wallet')
            keys_before = sha(work / 'wallets/synthetic.keys')
            call('open_wallet', {'filename': 'synthetic', 'password': password})
            call('auto_refresh', {'enable': False})
            assert call('get_address')['address'] == address
            observe('idle_reopened_wallet')
            call('close_wallet')
            keys_after = sha(work / 'wallets/synthetic.keys')
            assert keys_before == keys_after
            record['synthetic_wallet'] = {'created': True, 'same_password_reopened': True,
                                          'address_sha256': hashlib.sha256(address.encode()).hexdigest(),
                                          'encrypted_keys_sha256_before': keys_before, 'encrypted_keys_sha256_after': keys_after,
                                          'balance': 0, 'idle_observation_seconds': 20}
            (out / 'process-samples.json').write_text(json.dumps(observations, indent=2) + '\n')
            record['status'] = 'bounded_observation_completed'
    except Exception as error:
        record['status'] = 'failed'
        record['error'] = {'type': type(error).__name__, 'message': str(error)}
    finally:
        if process is not None and process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=5)
        record['tracer_exit_code'] = process.returncode if process is not None else None
        record['artifacts'] = [{'name': p.name, 'bytes': p.stat().st_size, 'sha256': sha(p),
                                'public': not p.name.startswith('private-')} for p in sorted(out.iterdir()) if p.is_file() and p != result_path]
        save()
    return 0 if record['status'] == 'bounded_observation_completed' else 1


NAMESPACE = r'''
mount --make-rprivate /
root="$1"
stage="$2"
mount --bind "$root" "$root"
mount --bind "$stage/work" "$root/work"
mount --bind "$stage/out" "$root/qa-out"
mount -t tmpfs -o size=128m,mode=1777,nosuid,nodev tmpfs "$root/tmp"
mount -t tmpfs -o size=8m,mode=755,nosuid tmpfs "$root/dev"
for name in null zero random urandom; do
  touch "$root/dev/$name"
  mount --bind "/dev/$name" "$root/dev/$name"
done
ln -s /proc/self/fd "$root/dev/fd"
mkdir "$root/dev/shm"
mount -t tmpfs -o size=64m,mode=1777,nosuid,nodev tmpfs "$root/dev/shm"
mount -t proc -o ro,nosuid,nodev,noexec proc "$root/proc"
ip link set lo up
ip -j address > "$stage/out/interfaces-before-pivot.json"
ip -j route > "$stage/out/routes-before-pivot.json"
cd "$root"
pivot_root . .oldroot
umount -l /.oldroot
mount -o remount,bind,ro /
exec /usr/bin/setpriv --bounding-set=-all --inh-caps=-all --ambient-caps=-all --no-new-privs /usr/bin/env -i PATH=/usr/bin:/bin LC_ALL=C.UTF-8 TMPDIR=/tmp /usr/bin/python3 -B /analysis.py --inside
'''


def outside(root):
    assert RPC.stat().st_size == 18569864 and sha(RPC) == RPC_SHA
    assert root.is_absolute() and root.is_dir() and not root.is_symlink()
    assert root.parent.name.startswith('cath-debian13-134-analysis-root-')
    root_receipt = json.loads((root.parent / 'receipt.json').read_text())
    assert root_receipt['status'] == 'prepared' and root_receipt['root'] == str(root)
    stage = Path(tempfile.mkdtemp(prefix='cath-debian13-134-observation-', dir='/home/sentinelx/lajkto-engine'))
    stage.chmod(0o700)
    for name in ('work', 'out'):
        (stage / name).mkdir(mode=0o700)
    for name in ('work', 'qa-out', 'tmp', 'dev', 'proc', '.oldroot', 'opt'):
        (root / name).mkdir(exist_ok=True)
    target_rpc = root / 'opt/cath-wallet-rpc'
    assert not target_rpc.is_symlink()
    if target_rpc.exists():
        assert target_rpc.is_file() and sha(target_rpc) == RPC_SHA
    else:
        shutil.copyfile(RPC, target_rpc)
        target_rpc.chmod(0o755)
    shutil.copyfile(__file__, root / 'analysis.py')
    shutil.copyfile(__file__, stage / 'analysis.py')
    host_namespaces = {n: os.readlink('/proc/self/ns/' + n) for n in ('user', 'mnt', 'pid', 'net', 'ipc', 'uts')}
    (root / 'expected-host-namespaces.json').write_text(json.dumps(host_namespaces))
    assert not (root / 'etc/resolv.conf').is_symlink()
    (root / 'etc/resolv.conf').write_text('nameserver 127.0.0.1\n')
    command = ['timeout', '--signal=TERM', '--kill-after=5', '120', 'unshare', '--user', '--map-root-user', '--mount',
               '--pid', '--net', '--ipc', '--uts', '--fork', '--kill-child=SIGKILL', '/bin/bash', '-euc',
               NAMESPACE, 'cath-offline-analysis', str(root), str(stage)]
    receipt = {'schema': 'cath-debian13-134-observation-execution-v1', 'root_receipt_sha256': sha(root.parent / 'receipt.json'),
               'script_sha256': sha(__file__), 'rpc_sha256': RPC_SHA, 'host_namespaces': host_namespaces,
               'command': command, 'stage': str(stage), 'antivirus_finding_unresolved': True, 'release_clearance': False}
    print(json.dumps({'stage': str(stage)}), flush=True)
    with (stage / 'namespace.log').open('xb') as log:
        result = subprocess.run(command, env={'PATH': '/usr/sbin:/usr/bin:/sbin:/bin', 'LC_ALL': 'C.UTF-8', 'TMPDIR': str(stage / 'work')},
                                stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT, close_fds=True, timeout=135)
    receipt['exit_code'] = result.returncode
    receipt['namespace_log_sha256'] = sha(stage / 'namespace.log')
    if (stage / 'out/observation.json').exists():
        receipt['observation_sha256'] = sha(stage / 'out/observation.json')
    (stage / 'execution.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(json.dumps({'stage': str(stage), 'exit_code': result.returncode, 'execution_sha256': sha(stage / 'execution.json')}))
    return result.returncode


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--inside', action='store_true')
    parser.add_argument('--root', type=Path)
    options = parser.parse_args()
    raise SystemExit(inside() if options.inside else outside(options.root))
