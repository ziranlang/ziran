import os,json,time,hashlib,subprocess,resource,pathlib,statistics,sys
root=pathlib.Path.cwd(); work=pathlib.Path(sys.argv[1])/'extra'; work.mkdir(exist_ok=True); results=root/'profiles/compiler-speed-analysis/extra.jsonl'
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

cases=[('examples/hello-world/main.ts','Hello World','Hello Compiler'),('examples/lua-total/main.lua','{2, 3, 5}','{2, 3, 7}'),('examples/lua-total/main.py','[2, 3, 5]','[2, 3, 7]'),('examples/react/main.tsx','#225b48','#225b49')]
for case,old,new in cases:
 source=root/case; text=source.read_text(); assert old in text
 name=case.replace('examples/','').replace('/','-'); cache=work/(name+'-cache')
 for i in range(5):run(name+'/direct'+str(i),source,cache,driver='build/ziran-compile')
 for i in range(3):run(name+'/semantic'+str(i),source,cache,text.replace(old,new),driver='./ziran')
for case in ['examples/react/main.tsx','examples/lua-total/main.py']:
 source=root/case; name=source.parent.name; cache=work/(name+'-cache')
 for i in range(3):run(name+'/check'+str(i),source,cache,driver='build/ziran-compile',command='check')
