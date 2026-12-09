#!/usr/bin/env python3
"""Build and run synthetic payment-routing QA in a new network namespace.

No wallet application, wallet engine, signing or relay executable is started.
Required native dependencies are supplied explicitly and checked against the
recorded source/library hashes. This script never downloads dependencies.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import subprocess


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--native-source', required=True, type=Path)
    parser.add_argument('--native-build', required=True, type=Path)
    parser.add_argument('--wallet-source', required=True, type=Path)
    parser.add_argument('--work-dir', required=True, type=Path,
                        help='New, nonexistent output directory; its parent must exist')
    parser.add_argument('--compiler', default='g++')
    parser.add_argument('--moc', type=Path)
    args = parser.parse_args()
    here = Path(__file__).resolve().parent
    native = args.native_source.resolve()
    build = args.native_build.resolve()
    wallet = args.wallet_source.resolve()
    work = args.work_dir.resolve()
    manifest = json.loads((here / 'source-provenance.json').read_text())
    roots = {'native': native, 'native-build': build, 'wallet': wallet}
    for name, expected in manifest['hashes'].items():
        root, relative = name.split('/', 1)
        if sha(roots[root] / relative) != expected:
            raise SystemExit('Pinned dependency changed: ' + name)

    # Verify that the retained Qt parser helpers are still verbatim excerpts.
    pq = (wallet / 'pqpayment.cpp').read_text()
    route = (here / 'router.h').read_text()
    fragments = [
        pq[pq.index('QString digest('):pq.index('std::optional<quint64> number(')],
        pq[pq.index('std::optional<quint64> amount('):pq.index('QString display(')],
    ]
    if not all(fragment in route for fragment in fragments):
        raise SystemExit('Pinned Qt helper excerpt changed; review its provenance')
    scope = (wallet / 'nativewallet.cpp').read_text()
    if '"allow_openalias",false' not in scope or '"any_net_type",false' not in scope:
        raise SystemExit('Pinned wallet native-parser policy changed')

    work.mkdir(parents=False, exist_ok=False)
    compiler_tmp = work / 'compiler-tmp'
    compiler_tmp.mkdir()
    runtime = work / 'runtime'
    runtime.mkdir(mode=0o700)
    env = dict(os.environ, TMPDIR=str(compiler_tmp), XDG_RUNTIME_DIR=str(runtime),
               XDG_CACHE_HOME=str(work / 'cache'), XDG_CONFIG_HOME=str(work / 'config'),
               QT_QPA_PLATFORM='offscreen', QT_QUICK_BACKEND='software')

    def command(argv, log):
        result = subprocess.run([str(x) for x in argv], cwd=work, env=env,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, timeout=180, check=False)
        (work / log).write_text(result.stdout)
        if result.returncode:
            print(result.stdout[-12000:])
            raise SystemExit(f'{log}: process failed with exit {result.returncode}')
        return result.stdout

    def qt_flags(*modules):
        return shlex.split(subprocess.check_output(
            ['pkg-config', '--cflags', '--libs', *modules], text=True))

    includes = [here, work, native / 'external/rapidjson/include',
                native / 'external/easylogging++', native / 'src',
                native / 'contrib/epee/include', native / 'external',
                native / 'external/supercop/include', build / 'generated_include',
                build / 'translations', wallet]
    flags = [args.compiler, '-std=c++20', '-O0', '-Wno-deprecated-declarations',
             '-ffunction-sections', '-fdata-sections', '-fPIC',
             '-DCATH_NETWORK_BUILD', '-DCATH_STAKING_HEIGHT=10000ULL',
             '-DBOOST_NO_AUTO_PTR', '-DAUTO_INITIALIZE_EASYLOGGINGPP',
             *['-I' + str(path) for path in includes]]
    command([*flags, here / 'native-fixture.cpp', '-c', '-o', 'native-fixture.o'],
            'build-fixture.log')
    command([*flags, native / 'src/cryptonote_basic/cryptonote_basic_impl.cpp',
             '-c', '-o', 'native-parser.o'], 'build-parser.log')
    libraries = [build / x for x in (
        'src/crypto/libcncrypto.a', 'src/common/libcommon.a',
        'contrib/epee/src/libepee.a', 'external/easylogging++/libeasylogging.a')]
    link = ['native-parser.o', 'native-fixture.o', '-Wl,--gc-sections',
            '-Wl,--start-group', *libraries, '-Wl,--end-group', '-lboost_thread',
            '-lboost_filesystem', '-lunbound', '-lssl', '-lcrypto', '-lpthread']
    command([*flags, here / 'test_router.cpp', *link, *qt_flags('Qt6Core'),
             '-o', 'router-tests'], 'build-router.log')
    if args.moc:
        moc = args.moc.resolve()
    else:
        libexec = subprocess.check_output(
            ['pkg-config', '--variable=libexecdir', 'Qt6Core'], text=True).strip()
        moc = Path(libexec) / 'moc'
    if not moc.is_file():
        raise SystemExit('Qt moc was not found; supply --moc explicitly')
    command([moc, here / 'glue.cpp', '-o', 'glue.moc'], 'moc.log')
    command([*flags, here / 'glue.cpp', *link,
             *qt_flags('Qt6QuickTest', 'Qt6Qml', 'Qt6Quick'), '-o', 'ui-tests'],
            'build-ui.log')

    # A missing/forbidden user network namespace is a failed gate, not a reason
    # to rerun tests with the host's network access.
    router_log = command(['unshare', '-Urn', '--', work / 'router-tests'],
                         'router-results.log')
    ui_log = command(['unshare', '-Urn', '--', work / 'ui-tests',
                      '-input', here / 'tests'], 'ui-results.log')
    core = re.search(r'(\d+)/(\d+) passed', router_log)
    gui = re.search(r'Totals: (\d+) passed, (\d+) failed, (\d+) skipped', ui_log)
    if not core or core[1] != core[2] or not gui or gui.groups()[1:] != ('0', '0'):
        raise SystemExit('Expected successful test summaries missing')
    source_files = {}
    for path in sorted(here.rglob('*')):
        if (path.is_file() and path.suffix in {'.cpp', '.h', '.qml', '.py', '.json'}
                and 'evidence' not in path.relative_to(here).parts
                and path.name != 'results.json'):
            source_files[str(path.relative_to(here))] = sha(path)
    receipt = {
        'schema': 'cath-payment-routing-qa-result-v1',
        'qa_only': True, 'production_feature_enabled': False,
        'native_parser_recompiled': True, 'private_network_namespace': True,
        'signer_or_wallet_rpc_started': False, 'transactions_submitted': 0,
        'core_checks_passed': int(core[1]),
        'qt_quick_cases_passed_including_init_cleanup': int(gui[1]),
        'qt_version': subprocess.check_output(
            ['pkg-config', '--modversion', 'Qt6Core'], text=True).strip(),
        'input_digests': manifest['hashes'], 'qa_source_digests': source_files,
        'native_library_rebuild_claim': False,
    }
    (work / 'results.json').write_text(json.dumps(receipt, indent=2) + '\n')
    print(router_log, end='')
    print(ui_log, end='')
    print(json.dumps(receipt, indent=2))


if __name__ == '__main__':
    main()
