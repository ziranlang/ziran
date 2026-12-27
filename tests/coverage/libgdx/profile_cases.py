"""Observe libGDX profiler forwarding, argument order, counters and return values.

The terminal call recorder never renders. Each case exercises the interceptor
it names. The GL interface signatures used for the recorder earn no credit.
"""
import json
from pathlib import Path
from collections import defaultdict

ROOT=Path(__file__).resolve().parents[3]
G='com.badlogic.gdx.graphics.'
P=G+'profiling.'
BASE=P+'GLInterceptor'
LEVELS=(20,30,31,32)
IMPORTS=[(P+'GL'+str(n)+'Interceptor','gl.c') for n in LEVELS]+[(BASE,'gl.c'),(G+'GL32','gl.c')]



def methods():
    # GL30 redeclares one GL20 overload. One recorder handles both calls.
    for row in json.loads(Path(__file__).with_name('gl_calls.json').read_text()):
        level,raw=row.split()
        sig,result=raw.split(':')
        name,args=sig[:-1].split('(')
        yield int(level),name,args.split(',') if args else [],result


METHODS=list(methods())


def signature(name,types):
    return name+'('+','.join('java.lang.'+t if t.startswith('String') else t for t in types)+')'


def field(t,i):
    return 'ref'+t.split('.')[-1].replace('[]','Array').replace('$','')+str(i)


def arg(t,i,java,receiver):
    if t=='int': return str(17+i*3)
    if t=='long': return '4294967324'+('L' if java else '')
    if t=='float': return str(i+1)+'.25'+('f' if java else '')
    if t=='boolean': return 'true' if i%2 else 'false'
    if t=='String': return f'"slot{i}"'
    return receiver+'.'+field(t,i)


def result_value(result,java):
    return {'int':'97','boolean':'true','String':'"recorded"','long':'4294967311'+('L' if java else ''),'java.nio.Buffer':'this.returnBuffer'}[result]


def recorder(java):
    yield 'public final class ProfileTrace implements GL32 { public int trace=0; public int checks=0; public int error=0; public GL32 driver(){return this;}\n' if java else 'class ProfileTrace implements GL32Calls { trace=0; checks=0; error=0; driver():GL32Calls{return this;}\n'
    fields={'returnBuffer':'java.nio.Buffer'}
    by_name=defaultdict(list)
    for index,(_,name,types,result) in enumerate(METHODS,1):
        by_name[name].append((index,types,result))
        for i,t in enumerate(types):
            if arg(t,i,java,'this').startswith('this.'): fields[field(t,i)]=t
    for key,t in fields.items():
        if java:
            if t.endswith('[]'): value='new '+t[:-2]+'[2]'
            elif t.endswith('DebugProc'): value='(source,type,id,severity,message)->{this.trace++;}'
            else: value=('java.nio.ByteBuffer' if t=='java.nio.Buffer' else t)+'.allocate(2)'
            yield f'public {t.replace("$",".")} {key}={value};\n'
        else: yield f'{key}='+('{onMessage(){}}' if t.endswith('DebugProc') else '["a","b"]' if t=='String[]' else '[3,5]')+';\n'
    for name,overloads in by_name.items():
        if not java: yield name+'(...p:any[])'+(':any' if name=='glGetActiveUniformBlockName' else '')+' { '
        for index,types,result in overloads:
            if java:
                params=','.join(t.replace('$','.')+f' v{i}' for i,t in enumerate(types))
                yield f'public {result} {name}({params}) {{ '
            if name=='glGetError': yield 'this.checks++; return this.error; }\n';continue
            tests=[] if java else [f'p.length=={len(types)}']
            for i,t in enumerate(types):
                param=f'v{i}' if java else f'p[{i}]'
                tests.append(param+'=='+arg(t,i,java,'this'))
            valid=' && '.join(tests) or 'true'
            ret='return;' if result=='void' else 'return '+result_value(result,java)+';'
            yield f'if ({valid}) {{ this.trace=this.trace*1000+{index}; {ret} }} '
            if java: yield 'throw new RuntimeException("wrong arguments"); }\n'
        if not java and name!='glGetError': yield 'throw new Error("wrong arguments"); }\n'
    yield '}\n'


def fixtures(java=True):
    for level in LEVELS:
        owner=P+f'GL{level}Interceptor'
        new='new Trace20(d)' if level==20 and java else 'new GL'+str(31 if level==30 else level)+'Interceptor(null,d.driver())'
        start=f'var d=new ProfileTrace(); var g={new}; '
        if level>30:
            yield owner,f'<init>({P}GLProfiler,{G}GL{level})',start+'g.glClear(17); return d.trace+g.getCalls();'
        for version,name,types,result in METHODS:
            if version!=level and not(level==30 and version==20):continue
            call='g.'+name+'('+','.join(arg(t,i,java,'d') for i,t in enumerate(types))+')'
            code=call+'; '
            extra=''
            if result!='void':
                code='var out='+call+'; '
                extra=' + "/" + '+('(out==d.returnBuffer ? 1 : 0)' if result=='java.nio.Buffer' else 'out')
            body=start+code+'return "call/"+d.trace+"/"+d.checks+"/"+g.getCalls()+"/"+g.getDrawCalls()+"/"+g.getTextureBindings()+"/"+g.getShaderSwitches()+"/"+g.getVertexCount().count+"/"+(int)g.getVertexCount().total'+extra+';'
            yield owner,signature(name,types),body
    start='var d=new ProfileTrace(); var g=new GL32Interceptor(null,d.driver()); g.glBindTexture(17,20); g.glUseProgram(17); g.glDrawArrays(17,20,23); '
    for expr in ['getCalls()', 'getTextureBindings()', 'getDrawCalls()', 'getShaderSwitches()', 'getVertexCount().total']:
        yield BASE,expr.split('.')[0],start+'return g.'+expr+';'
        yield BASE,'reset()',start+'g.reset(); return g.'+expr+';'
    yield P+'GL30Interceptor','glGetError()','var d=new ProfileTrace(); d.error=1282; var g=new GL31Interceptor(null,d.driver()); return g.glGetError();'
    for error in [0,1280,1281,1282,1285,1286,9999]:
        yield BASE,'resolveErrorNumber(int)',f'return GLInterceptor.resolveErrorNumber({error});'


def cases():
    for i,(owner,sig,_) in enumerate(fixtures()): yield owner,sig,f'profileCase{i}()'


def helpers(language):
    java=language=='java'
    if java: yield "static class Trace20 extends GL20Interceptor { Trace20(ProfileTrace trace){super(null,trace);} }\n"
    else:
        yield from recorder(False)
    for i,(_,_,body) in enumerate(fixtures(java)):
        if java: yield f'static Object profileCase{i}() {{ {body} }}\n'
        else: yield f'function profileCase{i}() {{ '+body.replace('var ','const ').replace('(int)','')+' }\n'


def java_import(directory):
    # The JVM and ZX provide the same test-only terminal recorder to the Java
    # client. Only the probes namespace is bound here. All interceptors come
    # from the pinned JAR and the production gl.c entry respectively.
    fixture=directory/'fixture'
    fixture.mkdir(exist_ok=True)
    (fixture/'ProfileTrace.java').write_text('package probes;\nimport com.badlogic.gdx.graphics.GL32;\n'+''.join(recorder(True)))
    (directory/'trace.ts').write_text(f'import {{GL32Calls}} from "{ROOT}/modules/gdx/gl.c";\nexport '+''.join(recorder(False)))
    (directory/'java.bindings').write_text('probes.ProfileTrace trace.ts\n')
    return 'import probes.ProfileTrace;\n'
