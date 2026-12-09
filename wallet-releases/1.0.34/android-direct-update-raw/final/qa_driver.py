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
old_hash = '05bd63e792655ce497ce4d0acfdabf158aa1d1bf65652f1271f600e3ad636486'
new = new_hash = new_size = candidate = None
report = {'test':'actual old wallet download and Android installer', 'production_feed_changed':False,
          'apk_modified':False, 'historical_harness_unchanged':False, 'harness_revision':'qt-labelled-password-field-v2', 'steps':[]}
engine = forward = secret = emu = server = None
installed = False
def sanitized(value):
    text=json.dumps(value,ensure_ascii=False)
    return json.loads(text.replace(secret,'[synthetic credential omitted]')) if secret else value
def save(): (d/'direct-update-progress.json').write_text(json.dumps(sanitized(report),indent=2))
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
    (d/(label+'.json')).write_text(json.dumps(visible,indent=2,ensure_ascii=False))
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

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*a): pass
    def do_GET(self):
        path=self.path.split('?')[0]
        if path=='/cath/mainnet/':
            version=(d/'feed-version.txt').read_text().strip()
            assert version in ('1.0.33','1.0.34')
            data=('<!doctype html><html><body><a href="https://lajkto.eu/cath/downloads/CATH-Wallet-Android-arm64-'+version+'.apk">Android '+version+'</a></body></html>').encode()
            content_type='text/html; charset=utf-8'
        elif new and path=='/cath/downloads/'+new.name:
            data=new.read_bytes()
            assert len(data)==new_size and hashlib.sha256(data).hexdigest()==new_hash
            content_type='application/vnd.android.package-archive'
        elif new and path=='/cath/downloads/CATH-Wallet-Android-arm64-1.0.34-SHA256SUMS.txt':
            data=(new_hash+'  '+new.name+'\n').encode();content_type='text/plain'
        else:
            self.send_error(404)
            with (d/'https-requests.jsonl').open('a') as f:f.write(json.dumps({'path':path,'status':404})+'\n')
            return
        self.send_response(200);self.send_header('Content-Type',content_type)
        self.send_header('Content-Length',str(len(data)));self.end_headers()
        self.wfile.write(data)
        with (d/'https-requests.jsonl').open('a') as f:
            f.write(json.dumps({'path':path,'status':200,'bytes':len(data),'sha256':hashlib.sha256(data).hexdigest()})+'\n')

try:
    for port in (c['adb_port'],c['emulator_port'],c['emulator_port']+1,c['tls_port']):
        with socket.socket() as sock:sock.bind(('127.0.0.1',port))
    assert hashlib.sha256(old.read_bytes()).hexdigest()==old_hash
    assert old.stat().st_size==47038641
    (d/'feed-version.txt').write_text('1.0.33')
    server=http.server.ThreadingHTTPServer(('127.0.0.1',c['tls_port']),Handler)
    context=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(str(d/'tls/server.pem'),str(d/'tls/server.key'))
    server.socket=context.wrap_socket(server.socket,server_side=True)
    threading.Thread(target=server.serve_forever,daemon=True).start()
    log=(d/'emulator.log').open('wb')
    emu=sp.Popen([str(sdk/'emulator/emulator.exe'),'-avd',c['avd_name'],
        '-no-window','-no-audio','-no-metrics','-no-snapshot','-no-boot-anim',
        '-writable-system','-gpu','swiftshader_indirect','-memory','3072','-cores','2',
        '-port',str(c['emulator_port']),'-accel','on','-camera-back','none','-camera-front','none',
        '-http-proxy','http://127.0.0.1:1'],env=env,cwd=d,stdout=log,stderr=log)
    for _ in range(90):
        if emu.poll() is not None: raise RuntimeError('emulator exited before readiness')
        try:
            if sh('getprop','sys.boot_completed')=='1':break
        except Exception:pass
        time.sleep(2)
    else: raise RuntimeError('boot timeout')
    own()
    # A fresh blank emulator has no wallet or user data. Guard networking before
    # installing or opening either tested APK.
    sh('cmd','connectivity','airplane-mode','enable');sh('svc','wifi','disable')
    sh('wm','size','390x844');sh('wm','density','160')
    assert sh('settings','get','global','airplane_mode_on')=='1'
    assert sh('cmd','wifi','status').splitlines()[0]=='Wifi is disabled'
    firewall()
    note('offline_clone_booted_and_egress_guarded',avd=c['avd_name'],
         adb_port=c['adb_port'],emulator_port=c['emulator_port'],writable_system_launch=True)
    root_result=run('root');time.sleep(2);run('wait-for-device');own()
    note('root_and_namespace_inspection',root=root_result,remount='temporary disposable namespace bind; no host trust changed',
         conscrypt_store=sh('ls','-ld','/apex/com.android.conscrypt/cacerts',check=False),
         namespace_tools=sh('which','nsenter',check=False))
    (d/'ready.json').write_text(json.dumps({'stage':'offline_writable_system_inspection','ok':True}))
    deadline=time.monotonic()+3300
    while time.monotonic()<deadline:
        if emu.poll() is not None:raise RuntimeError('owned emulator stopped unexpectedly')
        requests=sorted(d.glob('request-*.json'))
        pending=[p for p in requests if not (d/(p.stem.replace('request-','response-')+'.json')).exists()]
        if not pending:time.sleep(.4);continue
        p=pending[0];a=json.loads(p.read_text());action=a['action']
        out={};guard()
        try:
            if action=='inspect':
                out={'mounts':sh('mount'), 'ca_stores':sh('ls','-ld','/system/etc/security/cacerts','/apex/com.android.conscrypt/cacerts'),
                     'network':sh('ip','addr'), 'connectivity':sh('cmd','wifi','status'),
                     'namespaces':sh('su','0','ls','-l','/proc/1/ns/mnt','/proc/self/ns/mnt')}
            elif action=='guest_commands':
                # Explicit test operator commands only; all stay on this guarded disposable guest.
                out={'results':[sh(*cmd,timeout=60,check=False) for cmd in a['commands']]}
            elif action=='reverse_tls':
                out={'reverse':run('reverse','tcp:443','tcp:'+str(c['tls_port']))}
            elif action=='push_ca':
                out={'push':run('push',str(d/'tls/qa-ca.pem'),'/data/local/tmp/'+c['ca_filename'])}
            elif action=='attach_candidate':
                assert candidate is None
                data=json.loads((d/'candidate.json').read_text())
                assert data['package']==pkg and data['version_name']=='1.0.34' and data['version_code']==134
                assert data['publisher_certificate_sha256']=='d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb'
                assert re.fullmatch('[a-f0-9]{64}',data['sha256']) and re.fullmatch('[a-f0-9]{40}',data['source_commit'])
                artifact=Path(data['apk_windows']);assert artifact.name=='CATH-Wallet-Android-arm64-1.0.34.apk'
                payload=artifact.read_bytes();assert len(payload)==data['bytes'] and hashlib.sha256(payload).hexdigest()==data['sha256']
                new=artifact;new_hash=data['sha256'];new_size=data['bytes'];candidate=data
                out={'sha256':new_hash,'bytes':new_size,'source_commit':data['source_commit'],'attached':True}
            elif action=='feed34':
                assert candidate is not None
                (d/'feed-version.txt').write_text('1.0.34');out={'local_feed':'1.0.34'}
            elif action=='install_old':
                assert 'Success' in run('install','--no-streaming',str(old),timeout=120)
                installed=True;before=pkgdata();assert (before['version'],before['code'])==('1.0.33','133')
                sh('pm','grant',pkg,'android.permission.POST_NOTIFICATIONS')
                sh('settings','put','system','screen_off_timeout','1200000')
                sh('input','keyevent','KEYCODE_WAKEUP');sh('wm','dismiss-keyguard')
                out={'package':before,'launch':sh('am','start','-W','-n',pkg+'/.CathActivity')}
                time.sleep(3);sh('am','force-stop',pkg)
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
            elif action=='prepare_wallet':
                wallet_path=before['path']+'/files/native-mainnet'
                sh('su',before['uid'],'mkdir','-p',wallet_path)
                start_native();secret='Qa'+secrets.token_hex(6)
                rpc('create_wallet',{'filename':'cath','password':secret,'language':'English'},timeout=120)
                address=rpc('get_address',{'account_index':0})['address'];assert len(address)>90
                assert rpc('get_balance',{'account_index':0})['balance']==0
                marker='disposable-direct-update-'+secrets.token_hex(5)
                rpc('add_address_book',{'address':address,'description':marker})
                rpc('store',{});rpc('close_wallet',{});stop_native()
                original_file=key_evidence()
                out={'synthetic_wallet':True,'zero_funds':True,'self_contact':True}
                sh('am','start','-W','-n',pkg+'/.CathActivity');time.sleep(3)
            elif action=='launch':out={'launch':sh('am','start','-W','-n',pkg+'/.CathActivity')}
            elif action=='snapshot':out={'nodes':snapshot(a['label'])}
            elif action=='tap':touch(a['x'],a['y']);out={'tapped':[a['x'],a['y']]}
            elif action=='swipe':
                assert len(a['coords'])==4 and all(isinstance(v,int) and 0<v<844 for v in a['coords'])
                sh('input','swipe',*a['coords'],a.get('ms',450));out={'swiped':a['coords']}
            elif action=='type_wallet_password':
                assert secret
                ns=nodes()
                fields=[x for x in ns if x.get('package')==pkg and
                        x.get('class') in ('android.widget.EditText','android.view.View$VirtualChild') and
                        title(x) in ('Wallet password','Heslo peněženky') and
                        x.get('enabled')=='true' and x.get('focusable')=='true' and
                        x.get('bounds')!='[0,0][0,0]']
                assert len(fields)==1, 'Expected exactly one labelled wallet-password field'
                field=fields[0]
                b=[int(v) for v in re.findall(r'\d+',field.get('bounds',''))]
                touch((b[0]+b[2])//2,(b[1]+b[3])//2);sh('input','text',secret)
                if re.search(r'mInputShown\s*=\s*true',sh('dumpsys','input_method')):sh('input','keyevent','4')
                out={'synthetic_password_entered':True}
            elif action=='package':out={'package':pkgdata()}
            elif action=='check_preservation':
                after=pkgdata();assert (after['version'],after['code'])==('1.0.34','134')
                assert all(after[k]==before[k] for k in ('uid','path','firstInstallTime'))
                assert key_evidence()==original_file
                sh('am','force-stop',pkg);start_native()
                rpc('open_wallet',{'filename':'cath','password':secret},timeout=120)
                assert rpc('get_address',{'account_index':0})['address']==address
                entries=rpc('get_address_book',{'entries':[]})['entries']
                assert len(entries)==1 and entries[0]['address']==address and entries[0]['description']==marker
                assert rpc('get_balance',{'account_index':0})['balance']==0
                rpc('close_wallet',{});stop_native()
                out={'version':['1.0.34',134],'first_install_time_uid_path_preserved':True,
                     'encrypted_key_bytes_inode_preserved_before_open':True,
                     'same_native_address_synthetic_contact_zero_funds':True}
            elif action=='stop':
                out={'requested_stop':True}
                (d/(p.stem.replace('request-','response-')+'.json')).write_text(json.dumps(out,indent=2));break
            else:raise RuntimeError('unsupported explicit action')
            guard();note(action, result=out)
        except Exception as exc:
            out=sanitized({'error':type(exc).__name__,'message':str(exc)[:600]});note('action_failed',action=action,**out)
        (d/(p.stem.replace('request-','response-')+'.json')).write_text(json.dumps(out,indent=2,ensure_ascii=False))
    else:raise RuntimeError('bounded direct QA window expired')
finally:
    try:
        if emu and emu.poll() is None:
            try:
                own();sh('cmd','connectivity','airplane-mode','enable',check=False);sh('svc','wifi','disable',check=False)
                stop_native()
                if installed:run('uninstall',pkg,timeout=30,check=False)
                run('reverse','--remove','tcp:443',check=False)
                run('emu','kill',timeout=15,check=False)
                emu.wait(timeout=20)
            finally:
                if emu.poll() is None:emu.terminate()
        if emu:call(prefix+['kill-server'],timeout=10,check=False)
    finally:
        if server:server.shutdown();server.server_close()
        save();print('Owned QA driver cleanup finished',flush=True)
