import concurrent.futures, os, subprocess, pathlib, sys
root=pathlib.Path(__file__).resolve().parents[1]
os.chdir(root)
bin=str(root/'build/engine-server')
cc=str(root/'build/pawncc')
plugin=str(root/'build/sample-plugin.so')
cases=[]
for name in ['entity','scene-cache','spatial-index']:
 cases.append((name+'-unit',[str(root/'build'/f'{name}-unit')],{}))
cases += [('integration',[sys.executable,'tests/integration.py',bin,plugin],{}),('browser',[sys.executable,'tests/browser_integration.py',bin],{}),('lua',[sys.executable,'tests/lua_integration.py',bin],{})]
for name in ['pawn','entity','gameplay','compat','bridge','nexus','mysql','reliable','scene','mobility','bridge_ui','amx_shift','snapshot','spatial']:
 cases.append((name,[sys.executable,'tests/'+name+'_integration.py',bin,cc],{}))
for name in ['entity','gameplay','compat','nexus','scene','mobility','snapshot','spatial']:
 cases.append((name+'-pawn-only',[sys.executable,'tests/'+name+'_integration.py',bin,cc],{'NEXUS_TEST_PAWN_ONLY':'1'}))
def run(case):
 name,cmd,extra=case
 try:
  p=subprocess.run(cmd,capture_output=True,text=True,errors='replace',timeout=95,env={**os.environ,**extra,'ENGINE_TEST_LUA_LIBRARY':'liblua5.4.so.0'})
  return name,p.returncode,p.stdout+p.stderr
 except Exception as e:return name,1,str(e)
fail=0;passed=0;skip=0
with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
 for f in concurrent.futures.as_completed([pool.submit(run,c) for c in cases]):
  n,c,o=f.result(); print(f'=== {n}: {c} ===\n{o}',flush=True)
  if c==0:passed+=1
  elif c==77:skip+=1
  else:fail+=1
print(f'TOTAL {len(cases)}: {passed} passed, {skip} skipped, {fail} failed',flush=True)
sys.exit(bool(fail))
