"""Disposable Android update test driver; never use on a real device."""
from pathlib import Path
import os, subprocess as sp, socket, time, json, hashlib, threading, ssl
import http.server, re, secrets, urllib.request, xml.etree.ElementTree as ET

d = Path(__file__).parent
c = json.loads((d / 'config.json').read_text())
sdk = Path('L:/Dev/CATH/Wallet/qa/cath-android-runtime/sdk')
env = dict(os.environ, ANDROID_HOME=str(sdk), ANDROID_SDK_ROOT=str(sdk),
           ANDROID_AVD_HOME=c['avds_windows'], ANDROID_EMULATOR_HOME=str(d/'emulator-home'),
           ANDROID_ADB_SERVER_PORT=str(c['adb_port']),
           ADB_SERVER_SOCKET='tcp:127.0.0.1:'+str(c['adb_port']))
prefix = [str(sdk/'platform-tools/adb.exe'), '-P', str(c['adb_port'])]
adb = prefix + ['-s', 'emulator-'+str(c['emulator_port'])]
pkg = 'eu.lajkto.cathwallet'
old = Path(c['old_apk_windows'])
old_hash = '0ab0b45e18bf3f1f00691d79b20c745f6589e0a0cc192c64522337836cf96d07'
new = new_hash = new_size = candidate = None
report = {'test':'actual old wallet download and Android installer', 'production_feed_changed':False,
          'apk_modified':False, 'historical_harness_unchanged':False, 'harness_revision':'qt-labelled-password-field-v2', 'steps':[]}
engine = forward = secret = emu = server = None
installed = False
def sanitized(value):
    text=json.dumps(value,ensure_ascii=False)
    return json.loads(text.replace(secret,'[synthetic credential omitted]')) if secret else value
def save(): (d/'install-progress.json').write_text(json.dumps(sanitized(report),indent=2),encoding='utf-8')
def note(step, **values):
    values=sanitized(values)
    report['steps'].append(dict(step=step, **values)); save()
    print(step+' '+json.dumps(values), flush=True)
def call(args, timeout=40, check=True):
    p=sp.run(args, stdout=sp.PIPE, stderr=sp.STDOUT, env=env,
             encoding='utf-8',errors='replace',timeout=timeout)
    if check and p.returncode: raise RuntimeError('command failed '+str(p.returncode)+': '+p.stdout[:350])
    return p.stdout.strip()
def run(*a,timeout=40,check=True): return call(adb+list(map(str,a)),timeout,check)
def sh(*a,timeout=40,check=True): return run('shell',*a,timeout=timeout,check=check)
def own(): assert sh('getprop','ro.boot.qemu.avd_name')==c['avd_name']
def guard():
    own()
    assert '-A OUTPUT -j CATH_QA_OUT' in sh('su','0','iptables','-S','OUTPUT')
    assert sh('su','0','iptables','-S','CATH_QA_OUT').splitlines()[-1]=='-A CATH_QA_OUT -j DROP'
    assert '-A OUTPUT ! -o lo -j DROP' in sh('su','0','ip6tables','-S','OUTPUT')
def firewall():
    own()
    sh('su','0','iptables','-N','CATH_QA_OUT')
    sh('su','0','iptables','-A','CATH_QA_OUT','-o','lo','-j','ACCEPT')
    sh('su','0','iptables','-A','CATH_QA_OUT','-p','udp','--sport','68','--dport','67','-d','255.255.255.255','-j','ACCEPT')
    sh('su','0','iptables','-A','CATH_QA_OUT','-j','DROP')
    sh('su','0','iptables','-I','OUTPUT','1','-j','CATH_QA_OUT')
    sh('su','0','ip6tables','-I','OUTPUT','1','!','-o','lo','-j','DROP')
    guard()
def pkgdata():
    result=sh('dumpsys','package',pkg)
    def take(p): return re.search(p,result,re.MULTILINE).group(1).strip()
    return {'version':take(r'versionName=([^\r\n]+)'), 'code':take(r'versionCode=(\d+)'),
            'firstInstallTime':take(r'firstInstallTime=([^\r\n]+)'),
            'uid':take(r'(?:appId|userId)=(\d+)'), 'path':take(r'dataDir=([^\r\n]+)')}
def nodes():
    f='/data/local/tmp/cath-direct-qa-view.xml'
    try:
        sh('uiautomator','dump',f)
        z=run('exec-out','cat',f)
        return list(ET.fromstring(z[z.index('<?xml'):]).iter('node'))
    finally: sh('rm','-f',f,check=False)
def title(n): return (n.get('text','')+' '+n.get('content-desc','')).strip()
def snapshot(label):
    assert re.fullmatch('[a-z0-9-]+',label)
    guard()
    png=sp.check_output(adb+['exec-out','screencap','-p'],env=env,timeout=30)
    assert png[:8]==b'\x89PNG\r\n\x1a\n'; (d/(label+'.png')).write_bytes(png)
    ns=nodes()
    visible=sanitized([{k:n.get(k,'') for k in ('text','content-desc','resource-id','bounds','clickable','password')}
             for n in ns if n.get('password')!='true']
    )
    (d/(label+'.json')).write_text(json.dumps(visible,indent=2,ensure_ascii=False),encoding='utf-8')
    note('snapshot',label=label,png_sha256=hashlib.sha256(png).hexdigest(),bytes=len(png))
    return visible
def touch(x,y):
    assert isinstance(x,int) and isinstance(y,int) and 0<x<390 and 0<y<844
    guard();sh('input','tap',x,y);time.sleep(1)
def stop_native():
    global engine, forward
    if engine: sh('su','0','kill',engine,check=False); engine=None
    if forward: run('forward','--remove','tcp:'+forward,check=False);forward=None
def rpc(method,args,timeout=20):
    assert method in ('get_version','create_wallet','open_wallet','get_address','get_balance','add_address_book','get_address_book','store','close_wallet')
    req=urllib.request.Request('http://127.0.0.1:'+forward+'/json_rpc',
        data=json.dumps(dict(jsonrpc='2.0',id='qa',method=method,params=args)).encode(),
        headers={'Content-Type':'application/json'})
    r=json.load(urllib.request.urlopen(req,timeout=timeout))
    if r.get('error'): raise RuntimeError('fixture RPC '+method+' error '+str(r['error'].get('code')))
    return r['result']
def start_native():
    global engine, forward
    exe=sh('pm','path',pkg).split('/base.apk')[0].removeprefix('package:')+'/lib/arm64/libcathwallet_rpc.so'
    assert sh('sha256sum',exe).split()[0]=='d53db39964ab0f92a1ef6e4e3d4b619a866d1e8767d7f592abc9ad59539c3520'
    forward=run('forward','tcp:0','tcp:46231'); assert forward.isdigit()
    command=f'{exe} --offline --daemon-address 127.0.0.1:46232 --non-interactive --wallet-dir {wallet_path} --rpc-bind-ip 127.0.0.1 --rpc-bind-port 46231 --disable-rpc-login --log-file {wallet_path}/fixture-rpc.log > /dev/null 2>&1 & echo $!'
    engine=sh(f"su {before['uid']} sh -c '{command}'"); assert engine.isdigit()
    for _ in range(25):
        try:
            if 'version' in rpc('get_version',{}): return
        except OSError: time.sleep(1)
    raise RuntimeError('fixture native RPC not ready')
def key_evidence():
    return [sh('su','0','stat','-c','%u:%i:%s',wallet_path+'/cath.keys'),
            sh('su','0','sha256sum',wallet_path+'/cath.keys').split()[0]]


report = {
 'schema':'cath-android-install-smoke-v1','result':'running','method':'adb-install-r',
 'source_commit':None,
 'old_artifact':{'package':pkg,'version_name':'1.0.35','version_code':135,
  'sha256':old_hash,'bytes':47059121},
 'new_artifact':None,'same_publisher':None,'checks':[],'steps':[],
 'scope':{'empty_wallet':True,'physical_device':False,'user_wallet_access':False,
          'updater_http_flow_retested':False,'guest_network_egress_blocked':True},
 'images':[]
}
def passed(name, **detail):
    assert not any(x['id']==name for x in report['checks'])
    report['checks'].append({'id':name,'status':'pass',**detail});save()
def owned_tap_label(label):
    matches=[n for n in nodes() if title(n)==label and n.get('enabled')=='true']
    assert len(matches)==1,'Expected one actionable '+label
    b=[int(v) for v in re.findall(r'\d+',matches[0].get('bounds',''))]
    touch((b[0]+b[2])//2,(b[1]+b[3])//2)
def take_image(label):
    out=snapshot(label)
    p=d/(label+'.png')
    report['images'].append({'name':p.name,'bytes':p.stat().st_size,
        'sha256':hashlib.sha256(p.read_bytes()).hexdigest(),'actual_installed_apk':True})
    save();return out
try:
    for port in (c['adb_port'],c['emulator_port'],c['emulator_port']+1):
        with socket.socket() as sock:sock.bind(('127.0.0.1',port))
    assert hashlib.sha256(old.read_bytes()).hexdigest()==old_hash
    assert old.stat().st_size==47059121
    log=(d/'emulator.log').open('wb')
    emu=sp.Popen([str(sdk/'emulator/emulator.exe'),'-avd',c['avd_name'],
        '-no-window','-no-audio','-no-metrics','-no-snapshot','-no-boot-anim',
        '-gpu','swiftshader_indirect','-memory','3072','-cores','2',
        '-port',str(c['emulator_port']),'-accel','on','-camera-back','none','-camera-front','none',
        '-http-proxy','http://127.0.0.1:1'],env=env,cwd=d,stdout=log,stderr=log)
    for _ in range(90):
        if emu.poll() is not None:raise RuntimeError('owned emulator exited before readiness')
        try:
            if sh('getprop','sys.boot_completed')=='1':break
        except Exception:pass
        time.sleep(2)
    else:raise RuntimeError('boot timeout')
    own();sh('cmd','connectivity','airplane-mode','enable');sh('svc','wifi','disable')
    sh('wm','size','390x844');sh('wm','density','160')
    assert sh('settings','get','global','airplane_mode_on')=='1'
    assert sh('cmd','wifi','status').splitlines()[0]=='Wifi is disabled'
    firewall()
    note('fresh_owned_emulator_booted',avd=c['avd_name'],ports=[c['adb_port'],c['emulator_port']],
         physical_device=False,egress_blocked=True,shared_sdk_unchanged=True)
    (d/'ready.json').write_text(json.dumps({'stage':'offline_guest_ready','ok':True}),encoding='utf-8')
    deadline=time.monotonic()+3000
    while time.monotonic()<deadline:
        if emu.poll() is not None:raise RuntimeError('owned emulator stopped unexpectedly')
        pending=[p for p in sorted(d.glob('request-*.json'))
                 if not (d/(p.stem.replace('request-','response-')+'.json')).exists()]
        if not pending:time.sleep(.4);continue
        p=pending[0];a=json.loads(p.read_text(encoding='utf-8'));action=a['action'];out={}
        guard()
        try:
            if action=='install_old':
                assert not installed
                assert 'Success' in run('install','--no-streaming',str(old),timeout=120)
                installed=True;before=pkgdata();assert (before['version'],before['code'])==('1.0.35','135')
                passed('old35_installed',package=before)
                sh('pm','grant',pkg,'android.permission.POST_NOTIFICATIONS')
                sh('settings','put','system','screen_off_timeout','1200000')
                sh('input','keyevent','KEYCODE_WAKEUP');sh('wm','dismiss-keyguard')
                sh('am','start','-W','-n',pkg+'/.CathActivity');time.sleep(3);sh('am','force-stop',pkg)
                prefs=before['path']+'/shared_prefs/cath_interface.xml'
                prefs_xml=ET.fromstring(sh('su','0','cat',prefs))
                node=next((x for x in prefs_xml if x.get('name')=='screenshots'),None)
                if node is None:node=ET.SubElement(prefs_xml,'boolean',{'name':'screenshots'})
                node.set('value','true');pf=d/'capture-prefs.xml'
                pf.write_bytes(ET.tostring(prefs_xml,encoding='utf-8',xml_declaration=True))
                run('push',str(pf),'/data/local/tmp/cath-qa-capture.xml')
                sh('su','0','cp','/data/local/tmp/cath-qa-capture.xml',prefs)
                sh('su','0','chown',before['uid']+':'+before['uid'],prefs)
                sh('rm','-f','/data/local/tmp/cath-qa-capture.xml');pf.unlink()
                out={'package':before}
            elif action=='prepare_wallet':
                assert installed and secret is None
                wallet_path=before['path']+'/files/native-mainnet'
                sh('su',before['uid'],'mkdir','-p',wallet_path)
                start_native();secret='Qa'+secrets.token_hex(6)
                rpc('create_wallet',{'filename':'cath','password':secret,'language':'English'},timeout=120)
                address=rpc('get_address',{'account_index':0})['address'];assert len(address)>90
                assert rpc('get_balance',{'account_index':0})['balance']==0
                marker='disposable-install-136-'+secrets.token_hex(5)
                rpc('add_address_book',{'address':address,'description':marker})
                rpc('store',{});rpc('close_wallet',{});stop_native()
                original_file=key_evidence()
                out={'synthetic_wallet':True,'zero_funds':True,'self_contact':True}
            elif action=='launch':
                out={'launch':sh('am','start','-W','-n',pkg+'/.CathActivity')}
                time.sleep(3)
            elif action=='force_stop':
                out={'force_stopped':sh('am','force-stop',pkg)}
            elif action=='snapshot':out={'nodes':take_image(a['label'])}
            elif action=='tap':touch(a['x'],a['y']);out={'tapped':[a['x'],a['y']]}
            elif action=='tap_label':
                owned_tap_label(a['label']);out={'tapped_label':a['label']}
            elif action=='swipe':
                assert len(a['coords'])==4 and all(isinstance(v,int) and 0<v<844 for v in a['coords'])
                sh('input','swipe',*a['coords'],a.get('ms',450));out={'swiped':a['coords']}
            elif action=='type_wallet_password':
                assert secret
                fields=[x for x in nodes() if x.get('package')==pkg and
                    x.get('class') in ('android.widget.EditText','android.view.View$VirtualChild') and
                    title(x) in ('Wallet password','Heslo peněženky') and
                    x.get('enabled')=='true' and x.get('focusable')=='true' and x.get('bounds')!='[0,0][0,0]']
                assert len(fields)==1,'Expected exactly one labelled wallet-password field'
                b=[int(v) for v in re.findall(r'\d+',fields[0].get('bounds',''))]
                touch((b[0]+b[2])//2,(b[1]+b[3])//2);sh('input','text',secret)
                if re.search(r'mInputShown\s*=\s*true',sh('dumpsys','input_method')):sh('input','keyevent','4')
                out={'synthetic_password_entered':True}
            elif action=='attach_candidate':
                assert candidate is None
                data=json.loads((d/'candidate.json').read_text(encoding='utf-8'))
                assert data['package']==pkg and data['version_name']=='1.0.36' and data['version_code']==136
                assert data['certificate_sha256']=='d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb'
                assert re.fullmatch('[a-f0-9]{64}',data['sha256']) and re.fullmatch('[a-f0-9]{40}',data['source_commit'])
                artifact=Path(data['apk_windows']);assert artifact.name=='CATH-Wallet-Android-arm64-1.0.36.apk'
                payload=artifact.read_bytes();assert len(payload)==data['bytes'] and hashlib.sha256(payload).hexdigest()==data['sha256']
                new=artifact;new_hash=data['sha256'];new_size=data['bytes'];candidate=data
                report['source_commit']=data['source_commit'];report['new_artifact']=data
                report['same_publisher']={'verified':True,'certificate_sha256':data['certificate_sha256'],
                                         'build_receipt_sha256':data['build_receipt_sha256']}
                out={'attached':True,'sha256':new_hash,'bytes':new_size}
            elif action=='install_new':
                assert candidate and original_file
                sh('am','force-stop',pkg)
                # Compare the persisted old wallet immediately before replacement.
                pre_replace=key_evidence()
                original_file=pre_replace
                assert 'Success' in run('install','-r','--no-streaming',str(new),timeout=120)
                after=pkgdata();assert (after['version'],after['code'])==('1.0.36','136')
                installed_path=sh('pm','path',pkg).removeprefix('package:')
                assert sh('sha256sum',installed_path).split()[0]==new_hash
                passed('new36_installed',package=after,installed_apk_sha256=new_hash)
                assert all(after[k]==before[k] for k in ('uid','path','firstInstallTime'))
                passed('install_identity_preserved',fields=['uid','path','firstInstallTime'])
                assert key_evidence()==original_file
                passed('encrypted_wallet_preserved_before_open',keys_hash_inode_bytes_equal=True)
                out={'package':after,'exact_apk_installed':True}
            elif action=='check_preservation':
                assert pkgdata()['code']=='136'
                sh('am','force-stop',pkg);start_native()
                rpc('open_wallet',{'filename':'cath','password':secret},timeout=120)
                assert rpc('get_address',{'account_index':0})['address']==address
                entries=rpc('get_address_book',{'entries':[]})['entries']
                assert len(entries)==1 and entries[0]['address']==address and entries[0]['description']==marker
                assert rpc('get_balance',{'account_index':0})['balance']==0
                rpc('close_wallet',{});stop_native()
                passed('original_password_address_contact',same_password=True,same_address=True,
                       same_self_contact=True,zero_funds=True)
                out={'preserved':True}
            elif action=='assert_gui_unlocked':
                assert pkgdata()['code']=='136'
                names={title(n) for n in nodes()}
                assert {'Overview','Send','Receive','History'}.issubset(names)
                assert 'Wallet password' not in names and 'Heslo peněženky' not in names
                activities=sh('dumpsys','activity','activities')
                assert any('topResumedActivity' in x and pkg+'/.CathActivity' in x for x in activities.splitlines())
                assert sh('pidof',pkg).strip()
                passed('actual_gui_unlock',foreground_activity=pkg+'/.CathActivity',overview_tabs_visible=True)
                out={'actual_gui_unlocked':True}
            elif action=='package':out={'package':pkgdata()}
            elif action=='stop':
                out={'requested_stop':True}
                (d/(p.stem.replace('request-','response-')+'.json')).write_text(json.dumps(out,indent=2),encoding='utf-8')
                break
            else:raise RuntimeError('unsupported explicit action')
            guard();note(action,result=out)
        except Exception as exc:
            out=sanitized({'error':type(exc).__name__,'message':str(exc)[:600]})
            note('action_failed',action=action,**out)
        (d/(p.stem.replace('request-','response-')+'.json')).write_text(json.dumps(out,indent=2,ensure_ascii=False),encoding='utf-8')
    else:raise RuntimeError('bounded direct QA window expired')
finally:
    cleanup_ok=False
    try:
        if emu and emu.poll() is None:
            own();sh('cmd','connectivity','airplane-mode','enable');sh('svc','wifi','disable')
            stop_native()
            if installed:
                assert 'Success' in run('uninstall',pkg,timeout=30)
                assert pkg not in sh('pm','list','packages',pkg)
            assert sh('settings','get','global','airplane_mode_on')=='1'
            run('emu','kill',timeout=15,check=False);emu.wait(timeout=20)
            cleanup_ok=True
    finally:
        if emu and emu.poll() is None:emu.terminate()
        if emu:call(prefix+['kill-server'],timeout=10,check=False)
        if cleanup_ok:passed('guest_cleanup',test_app_removed=True,owned_emulator_stopped=True,
                             host_trust_changed=False,shared_sdk_changed=False)
        required={'old35_installed','new36_installed','install_identity_preserved',
                  'encrypted_wallet_preserved_before_open','original_password_address_contact',
                  'actual_gui_unlock','guest_cleanup'}
        actual={x['id'] for x in report['checks'] if x['status']=='pass'}
        report['result']='passed' if required==actual else 'incomplete'
        save()
        (d/'android-install-smoke.json').write_text(json.dumps(sanitized(report),indent=2),encoding='utf-8')
        print('Owned QA driver cleanup finished',flush=True)
