"""Finite replay of the already visually observed synthetic updater workflow."""
from pathlib import Path
import json, time, sys

p=Path(__file__).parent
counter=7
events=[]

def wait_file(f, timeout=60):
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        if f.exists():
            try:return json.loads(f.read_text(encoding='utf-8'))
            except json.JSONDecodeError:pass
        if (p/'run.exit').exists():raise RuntimeError('controller exited before response')
        time.sleep(.25)
    raise TimeoutError(f.name)

def request(action, **kw):
    global counter
    counter+=1
    f=p/('request-%03d.json'%counter)
    assert not f.exists()
    tmp=f.with_suffix('.tmp');tmp.write_text(json.dumps(dict(action=action,**kw)),encoding='utf-8');tmp.replace(f)
    result=wait_file(p/('response-%03d.json'%counter),120)
    events.append({'request':counter,'action':action,'ok':'error' not in result})
    (p/'workflow-progress.json').write_text(json.dumps(events,indent=2))
    assert 'error' not in result, result
    return result

def snap(label):return request('snapshot',label=label)
def text_of(result):return '\n'.join(n.get('text','')+' '+n.get('content-desc','') for n in result.get('nodes',[]))
def tap(x,y):return request('tap',x=x,y=y)
def guest(commands):return request('guest_commands',commands=commands)['results']

try:
    for n in range(1,8):
        result=wait_file(p/('response-%03d.json'%n),180)
        assert 'error' not in result,result
    assert request('package')['package']['version']=='1.0.33'
    # Coordinates were visually observed on this exact unmodified .33 app at 390x844.
    tap(337,48)
    request('swipe',coords=[320,740,320,280],ms=500)
    request('swipe',coords=[320,740,320,280],ms=500)
    request('feed34')
    snap('old33-check-controls')
    tap(194,139)
    request('swipe',coords=[320,280,320,480],ms=500)
    time.sleep(2)
    snap('old33-update-offer')
    assert '"path": "/cath/mainnet/", "status": 200' in (p/'https-requests.jsonl').read_text()
    tap(194,487)
    end=time.monotonic()+45
    while time.monotonic()<end:
        if '"path": "/cath/downloads/CATH-Wallet-Android-arm64-1.0.34.apk", "status": 200' in (p/'https-requests.jsonl').read_text():break
        time.sleep(.5)
    else:raise RuntimeError('actual DownloadManager HTTPS fetch not observed')
    time.sleep(2)
    h=guest([['su','0','sha256sum','/data/user/0/eu.lajkto.cathwallet/cache/cath-update.apk'],['logcat','-d','-s','DownloadManager']])
    assert h[0].startswith('699250269893bf25606a45391c4c8bd2c100d323812d2f5bc9b511f3d9cc7f92 ')
    assert 'Finished with status SUCCESS' in h[1]
    snap('old33-verified-update-ready')
    tap(194,487)
    state=snap('system-install-source-permission')
    assert 'Allow from this source' in text_of(state)
    tap(348,374)
    snap('system-install-source-allowed')
    tap(28,52)
    tap(194,487)
    state=snap('system-update-confirmation')
    assert 'Do you want to update this app?' in text_of(state)
    tap(318,474)
    end=time.monotonic()+45
    while time.monotonic()<end:
        installed=request('package')['package']
        if installed['version']=='1.0.34' and installed['code']=='134':break
        time.sleep(2)
    else:raise RuntimeError('system update did not install .34')
    state=snap('system-update-result')
    assert 'App installed.' in text_of(state)
    base=guest([['pm','path','eu.lajkto.cathwallet']])[0]
    assert base.startswith('package:/data/app/') and base.endswith('/base.apk')
    h=guest([['sha256sum',base.removeprefix('package:')],['su','0','sha256sum','/data/user/0/eu.lajkto.cathwallet/files/native-mainnet/cath.keys'],['su','0','stat','-c','%u:%i:%s','/data/user/0/eu.lajkto.cathwallet/files/native-mainnet/cath.keys']])
    assert h[0].startswith('699250269893bf25606a45391c4c8bd2c100d323812d2f5bc9b511f3d9cc7f92 ')
    request('check_preservation')
    tap(256,474)
    guest([['am','force-stop','eu.lajkto.cathwallet']])
    assert 'LaunchState: COLD' in request('launch')['launch']
    time.sleep(5)
    snap('new34-cold-cover')
    tap(194,590)
    state=snap('new34-unlock-form')
    assert 'Wallet password' in text_of(state)
    result=request('type_wallet_password')
    assert result.get('synthetic_password_entered') is True
    tap(194,302)
    time.sleep(6)
    snap('new34-after-unlock')
    (p/'workflow-phase1.exit').write_text('0')
    print('Finite workflow completed through actual .34 GUI password entry and Unlock click; final visual inspection remains.')
except Exception as exc:
    (p/'workflow-phase1.exit').write_text('1')
    (p/'workflow-error.json').write_text(json.dumps({'request_counter':counter,'error':type(exc).__name__,'message':str(exc)},indent=2))
    raise
