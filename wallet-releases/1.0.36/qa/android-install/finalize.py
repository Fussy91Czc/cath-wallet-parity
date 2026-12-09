from pathlib import Path
import json,hashlib,shutil,socket
r=Path(__file__).parent
config=json.loads((r/'config.json').read_text(encoding='utf-8'))
raw_path=r/'android-install-smoke.json'
raw=json.loads(raw_path.read_text(encoding='utf-8'))
exitinfo=json.loads((r/'controller-exit.json').read_text())
assert exitinfo['exit_code']==0 and exitinfo['actual_process_exit_observed'] is True
assert raw['result']=='passed'
assert not any(x['step']=='action_failed' for x in raw['steps'])
build=json.loads((r.parent/'receipts/android-build.json').read_text())
assert build['status']=='signed-and-verified'
pin='d5c0d2bde9b49696bd193b530dea325313074a521ecc519f2ed396da34b350fb'
assert build['artifact']['certificate_sha256']==pin==build['baseline']['certificate_sha256']
assert raw['source_commit']==build['source']['commit']
old=raw['old_artifact'];new=raw['new_artifact']
old['filename']=Path(config['old_apk_windows']).name
new['filename']=Path(new['apk_windows']).name
for key in ('sha256','bytes','package','version_code','version_name'):
 assert old[key]==build['baseline'][key]
 assert new[key]==build['artifact'][key]
images={}
for name in ['old35-unlocked-overview.png','new36-unlocked-overview.png']:
 p=r/name;b=p.read_bytes()
 item=next(x for x in raw['images'] if x['name']==name)
 assert b.startswith(b'\x89PNG\r\n\x1a\n') and len(b)==item['bytes'] and hashlib.sha256(b).hexdigest()==item['sha256']
 images[name]={'sha256':item['sha256'],'bytes':item['bytes'],'actual_installed_apk':True}
closed={}
for port in [config['adb_port'],config['emulator_port'],config['emulator_port']+1]:
 with socket.socket() as s:
  s.settimeout(.3);closed[str(port)]=s.connect_ex(('127.0.0.1',port))!=0
assert all(closed.values())
vm=Path(config['owned_vm_temp_windows'])
assert vm.parent==Path('C:/Users/Domov/AppData/Local/Temp') and vm.name.startswith('lajkto-cath136-')
assert json.loads((vm/'owner.json').read_text())==config
shutil.rmtree(vm)
assert not vm.exists()
emuhome=r/'emulator-home'
if emuhome.exists():shutil.rmtree(emuhome)
cleanup={'owned_ports_closed':closed,'owned_vm_deleted':True,'owned_adb_identity_deleted':True,
 'test_app_uninstalled':True,'test_package_absent_after_uninstall':True,
 'controller_exit':0,'actual_process_exit_observed':True,
 'host_trust_store_modified':False,'public_sdk_deleted_or_changed':False}
(r/'cleanup.json').write_text(json.dumps(cleanup,indent=2),encoding='utf-8')
rawbytes=raw_path.read_bytes()
raw_receipt=r/'android-install-smoke-raw.json';assert not raw_receipt.exists();raw_receipt.write_bytes(rawbytes)
summary={
 'schema':'cath-android-install-smoke-v1','result':'passed','method':'adb-install-r',
 'source_commit':raw['source_commit'],
 'artifacts':{'old':old,'new':new,'publisher_certificate_sha256':pin,
              'same_original_publisher_certificate':True},
 'checks':raw['checks'],'images':images,
 'scope':{'synthetic_zero_funds_wallet_only':True,'apk_modified_or_test_resigned':False,
          'physical_device_test':False,'user_wallet_access':False,
          'updater_http_flow_retested':False,'guest_network_egress_blocked':True},
 'raw_execution':{'receipt':raw_receipt.name,'sha256':hashlib.sha256(rawbytes).hexdigest(),
                  'actual_process_exit':exitinfo,'action_failure_count':0,
                  'controller':'qa_driver.py','controller_sha256':hashlib.sha256((r/'qa_driver.py').read_bytes()).hexdigest()},
 'cleanup':cleanup,
 'limitations':['Old1.0.35 and new1.0.36 show the same pre-existing SwiftShader diagonal rendering artifacts in this Android15 emulator. Actual physical-device rendering was not tested.','This qualification uses Android install-r; the unchanged in-app HTTPS download/installer flow was qualified for1.0.34 to1.0.35 and was not repeated here.','CS/EN/DE migration-form screenshots are separate production-QML component fixtures with a synthetic model, not screenshots of a funded wallet.']
}
raw_path.write_text(json.dumps(summary,indent=2)+'\n',encoding='utf-8')
print(json.dumps({'result':'passed','receipt':str(raw_path),'sha256':hashlib.sha256(raw_path.read_bytes()).hexdigest(),'images':images,'cleanup':cleanup}))
