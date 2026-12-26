import os,json,time,hashlib,subprocess,resource,pathlib,statistics,sys
root=pathlib.Path.cwd(); work=pathlib.Path(sys.argv[1])/'v2'; work.mkdir(exist_ok=True); results=root/'profiles/compiler-speed-analysis/measurements.jsonl'
env=dict(os.environ,ZIRAN_ROOT=str(root),ZIRAN_BUILD_JOBS='1',MAKEFLAGS='-j1',OMP_NUM_THREADS='1',OPENBLAS_NUM_THREADS='1')
def digest(p):
 h=hashlib.sha256()
 with open(p,'rb') as f:
  for b in iter(lambda:f.read(65536),b''):h.update(b)
 return h.hexdigest()
def run(label,source,cache,overlay=None,driver='./ziran',command='build',image=None):
 out=work/(label.replace('/','-')+'.zx'); log=work/(label.replace('/','-')+'.log')
 args=[driver,command,str(image or source)]
 if command=='build':args+=['--target','zx','-o',str(out)]
 if overlay is not None:args+=['--overlay-stdin']
 e=dict(env,XDG_CACHE_HOME=str(cache)); before=digest(root/'build/ziran-compile'); start=time.perf_counter()
 with log.open('wb') as f:
  proc=subprocess.Popen(['timeout','180',*args],env=e,stdin=subprocess.PIPE,stdout=f,stderr=subprocess.STDOUT)
  if overlay is not None:proc.stdin.write(json.dumps({str(source.resolve()):overlay}).encode())
  proc.stdin.close()
  _,status,u=os.wait4(proc.pid,0); proc.returncode=os.waitstatus_to_exitcode(status)
 elapsed=time.perf_counter()-start; usage=dict(user=u.ru_utime,system=u.ru_stime,rss_kib=u.ru_maxrss)
 row=dict(usage=usage,label=label,source=str(source),command=args,cache=str(cache),wall=elapsed,code=proc.returncode,compiler=before,compiler_stable=before==digest(root/'build/ziran-compile'),log=str(log),artifact=str(out))
 if out.exists():row.update(sha256=digest(out),bytes=out.stat().st_size)
 with results.open('a') as f:f.write(json.dumps(row)+chr(10))
 print(json.dumps(row),flush=True)
 return row
cases=['examples/hello-world/main.ts','examples/lua-total/main.lua','examples/lua-total/main.py','examples/react/main.tsx','examples/react/main.c','examples/react/main.lua']
for case in cases:
 source=root/case; name=case.replace('examples/','').replace('/','-'); cache=work/(name+'-cache')
 original=source.read_text(); hash_before=digest(source)
 for i in range(3):run(name+'/clean'+str(i),source,work/(name+'-clean-cache'+str(i)))
 for i in range(5):run(name+'/warm'+str(i),source,cache)
 marker=chr(10)+('--' if source.suffix=='.lua' else '#' if source.suffix=='.py' else '//')+' compile speed analysis edit'+chr(10)
 for i in range(3):run(name+'/edit'+str(i),source,cache,original+marker+str(''))
 print('SOURCE_UNCHANGED',case,hash_before==digest(source),flush=True)
