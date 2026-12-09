import pathlib,hashlib,json,subprocess,types,os,re,datetime
stage=pathlib.Path('/home/sentinelx/lajkto-engine/cath-debian13-rebuild-lkn3czvg');e=stage/'evidence'
now=lambda:datetime.datetime.now(datetime.timezone.utc).isoformat()
recipe=e/'executed-rebuild-recipe.py';assert hashlib.sha256(recipe.read_bytes()).hexdigest()=='40f75a020e8b30773d6524db71200849511efae394ae6dad7ed9d6618673c0dd'
module=types.ModuleType('recorded_helpers');exec(compile(recipe.read_text(),str(recipe),'exec'),module.__dict__)
original=json.loads((e/'rebuild.json').read_text());assert original['source_commit']==module.COMMIT and original['status']=='running'
assert original['runs'][0]['binary']['sha256']=='ee2e0b7fc985c92b16c2a940da1da6be7e8744145039a6c8e7ac7eadf75e58ba'
receipt={'schema':'cath-debian13-native-rebuild-completion-v1','status':'running','started_utc':now(),'source_commit':module.COMMIT,'source_tree':original['source_tree'],'initial_receipt':{'name':'rebuild.json',**module.file_pin(e/'rebuild.json')},'initial_job':{'id':'job_f68e1b473cb5','status':'timeout','timeout_seconds':600,'exit_code':-1},'continuation_reason':'Execution tool time limit interrupted the second fresh build; continue its remaining target with unchanged configured source and flags.','original_configure_reused':True,'existing_objects_from_other_build_reused':False,'historical_home_override_repeated':False,'old_rpc_executed':False,'new_rpc_executed':False,'security_controls_changed':False,'wallet_data_accessed':False,'steps':[]}
try:
 inventory=json.loads((e/'source-files.json').read_text());before=json.loads((e/'toolchain-before.json').read_text())
 assert module.source_inventory(stage/'source-b')==inventory
 assert module.toolchain_snapshot()==before
 cache=module.parse_cache(stage/'build-b/CMakeCache.txt');assert all(cache.get(k)==v for k,v in {**module.PROFILE,**module.BUILD_OPTIONS}.items())
 env={'PATH':'/usr/bin:/bin','TMPDIR':str(stage/'tmp-b'),'LC_ALL':'C','LANG':'C','TZ':'UTC','SOURCE_DATE_EPOCH':str(original['source_date_epoch']),'CCACHE_DISABLE':'1','GIT_CONFIG_NOSYSTEM':'1','GIT_CONFIG_GLOBAL':'/dev/null','GIT_TERMINAL_PROMPT':'0','CMAKE_BUILD_PARALLEL_LEVEL':'4'}
 def run(name,argv):
  log=e/(name+'.log');step={'name':name,'argv':argv,'started_utc':now(),'log':log.name};receipt['steps'].append(step)
  with log.open('wb') as h:r=subprocess.run(argv,env=env,cwd=stage,stdout=h,stderr=subprocess.STDOUT)
  step.update(exit_code=r.returncode,finished_utc=now(),**module.file_pin(log));assert r.returncode==0,(name,r.returncode)
 run('b-build-continuation',['cmake','--build',str(stage/'build-b'),'--target','wallet_rpc_server','--parallel','4'])
 runs=[]
 for label in ['a','b']:
  source=stage/('source-'+label);binary=stage/('build-'+label)/'bin/cath-wallet-rpc-regtest'
  assert module.source_inventory(source)==inventory
  run(label+'-readelf-final',['readelf','-W','-h','-l','-d','-n',str(binary)])
  text=(e/(label+'-readelf-final.log')).read_text();assert '(RPATH)' not in text and '(RUNPATH)' not in text and 'GNU_RELRO' in text and 'BIND_NOW' in text and not re.search(r'GNU_STACK[^\n]*RWE',text)
  runs.append({'label':label,'relative_path':str(binary.relative_to(stage)),**module.file_pin(binary)})
 receipt['runs']=runs
 receipt['reproducible_same_host_two_builddirs']=runs[0]['sha256']==runs[1]['sha256'] and runs[0]['bytes']==runs[1]['bytes'];assert receipt['reproducible_same_host_two_builddirs']
 after=module.toolchain_snapshot();assert after==before
 module.write_json(e/'toolchain-after.json',after);receipt['toolchain_unchanged']=True
 original_source=pathlib.Path('/home/sentinelx/lajkto-engine/CATH-PostQuantum/native-production-pq-release')
 assert module.source_inventory(original_source)==inventory and not module.output(['git','status','--porcelain'],cwd=original_source)
 receipt['retained_source_unchanged']=True;receipt['profile']=module.PROFILE;receipt['status']='passed'
except Exception as error:
 receipt.update(status='failed',failure_type=type(error).__name__,failure_message=str(error));raise
finally:
 receipt['finished_utc']=now();module.write_json(e/'completion.json',receipt);print(json.dumps(receipt),flush=True)
