"""Observe libGDX profiler forwarding, argument order, counters and return values.

The terminal recorder never renders. Separate interface probes call through
the driver installed by GLProfiler and inspect its side effects after removal.
"""
import json
from pathlib import Path
from collections import defaultdict

ROOT=Path(__file__).resolve().parents[3]
G='com.badlogic.gdx.graphics.'
P=G+'profiling.'
BASE=P+'GLInterceptor'
LEVELS=(20,30,31,32)
IMPORTS=[(P+'GL'+str(n)+'Interceptor','gl.c') for n in LEVELS]+[(BASE,'gl.c'),(P+'GLProfiler','gl.c'),(P+'GLErrorListener','gl.c'),('com.badlogic.gdx.Gdx','game.c'),('com.badlogic.gdx.Graphics','game.c')]+[(G+f'GL{n}','gl.c') for n in LEVELS]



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
    yield from graphics_fixture(java)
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
            if name=='glGetError': yield 'this.checks++; ' + ('int' if java else 'const') + ' code=this.error; this.error=0; return code; }\n';continue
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


PROFILER = P + 'GLProfiler'
LISTENER = P + 'GLErrorListener'
GDX = 'com.badlogic.gdx.Gdx'
GRAPHICS = 'com.badlogic.gdx.Graphics'


def graphics_fixture(java):
    # The JDK needs a Graphics implementation. Supply only the GL service slots
    # used by the test. ZX uses its own game.c service slots directly.
    if java:
        # ShaderProgram's managed registry keys entries by the application
        # installed here when both probe groups run in the same JVM.
        yield ('public String log=""; public void prepare(){ Gdx.graphics=new Slots(); '
               'Gdx.app=(Application)java.lang.reflect.Proxy.newProxyInstance('
               'Application.class.getClassLoader(),new Class<?>[]{Application.class},(p,m,a)->{ '
               'if(m.getName().equals("hashCode")) return System.identityHashCode(p); '
               'if(m.getName().equals("equals")) return p==a[0]; '
               'if(!m.getName().equals("error")) throw new AssertionError(m); '
               'log=a[0]+"/"+a[1];return null;}); }\n')
        yield 'static class Slots extends com.badlogic.gdx.backends.headless.mock.graphics.MockGraphics {\n'
        for level in LEVELS:
            yield f'GL{level} slot{level}; public GL{level} getGL{level}(){{return slot{level};}} public void setGL{level}(GL{level} value){{slot{level}=value;}}\n'
            if level > 20:
                yield f'public boolean isGL{level}Available(){{return slot{level}!=null;}}\n'
        yield '}\n'
    else:
        yield 'log=""; prepare(){const trace=this; Gdx.app={error(tag:string,msg:string){ trace.log=tag+"/"+msg; }} as any;}\n'


def installed_calls(java):
    # glVertexAttribPointer(Buffer) is redeclared in GL30 as well as GL20.
    for declared, name, types, result in METHODS:
        levels = [declared]
        if name == 'glVertexAttribPointer' and types[-1] == 'java.nio.Buffer':
            levels.append(30)
        for level in levels:
            setup = f'var d=new ProfileTrace(); var p=beginProfile(d,{level}); p.enable(); '
            setup += f'GL{level} gl=Gdx.gl{level}; ' if java else f'const gl:GL{level}=Gdx.gl{level}; '
            call = 'gl.'+name+'('+','.join(arg(t,i,java,'d') for i,t in enumerate(types))+')'
            value = ''
            if result != 'void':
                call = 'var out='+call
                value = ' + "/" + '+('(out==d.returnBuffer ? 1 : 0)' if result=='java.nio.Buffer' else 'out')
            # Dispatch a second, distinct call through the inherited GL20 slot.
            # This distinguishes a detached recorder from the installed chain.
            body = setup+call+'; gl.glBindTexture(17,20); p.disable(); '
            body += ('return "dispatch/"+d.trace+"/"+d.checks+"/"+p.getCalls()+"/"+p.getTextureBindings()'
                     '+"/"+p.getDrawCalls()+"/"+p.getShaderSwitches()+"/"+(int)p.getVertexCount().total'
                     f'+"/"+(Gdx.gl{level}==d.driver()?1:0)'+value+';')
            yield G+f'GL{level}', signature(name,types), body


def lifecycle(java):
    for level in LEVELS:
        base = f'var d=new ProfileTrace(); var p=beginProfile(d,{level}); '
        start = base+'p.enable(); p.enable(); '
        draw = start+('Gdx.gl.glDrawArrays(17,20,23); Gdx.gl.glUseProgram(17); Gdx.gl.glBindTexture(17,20); ' if java else
                      'const gl:GL20=Gdx.gl; gl.glDrawArrays(17,20,23); gl.glUseProgram(17); gl.glBindTexture(17,20); ')
        yield PROFILER,'<init>('+GRAPHICS+')',base+'return p.getListener()==GLErrorListener.LOGGING_LISTENER && !p.isEnabled();'
        yield PROFILER,'enable()',start+f'return Gdx.gl{level}!=d.driver() && Gdx.gl{level}==Gdx.gl;'
        yield PROFILER,'disable()',draw+'p.disable(); p.disable(); return "off/"+p.isEnabled()+"/"+(Gdx.gl20==d.driver()?1:0)+"/"+p.getCalls();'
        yield PROFILER,'isEnabled()',draw+'p.disable(); p.enable(); return p.isEnabled();'
        for stat in ['getCalls()', 'getTextureBindings()', 'getDrawCalls()', 'getShaderSwitches()', 'getVertexCount().total']:
            yield PROFILER,stat.split('.')[0],draw+'return p.'+stat+';'
            yield PROFILER,'reset()',draw+'p.reset(); return p.'+stat+';'
        for key in ['gl','gl'+str(level)]:
            yield GDX,key,start+f'return Gdx.{key}==Gdx.graphics.getGL{level}() && Gdx.{key}!=null;'
        yield GDX,'graphics',start+f'return Gdx.graphics.getGL{level}()!=d.driver();'
        for n in LEVELS:
            yield GRAPHICS,f'getGL{n}()',base+f'return Gdx.graphics.getGL{n}()==d.driver();'
            yield GRAPHICS,f'setGL{n}({G}GL{n})',base+f'Gdx.graphics.setGL{n}(null); return Gdx.graphics.getGL{n}()==null;'
            if n>20:
                yield GRAPHICS,f'isGL{n}Available()',base+f'return Gdx.graphics.isGL{n}Available();'
    yield PROFILER,'getListener()',base+'p.setListener(null); return p.getListener()==null;'
    yield PROFILER,'setListener('+LISTENER+')',base+'p.setListener(GLErrorListener.THROWING_LISTENER); return p.getListener()==GLErrorListener.THROWING_LISTENER;'
    for code in (1280,1282,1285,8899):
        call = 'Gdx.gl.glClear(17);'
        error = start+f'd.error={code}; '
        yield LISTENER,'LOGGING_LISTENER',error+call+' return d.log;'
        catch = 'catch(Exception e)' if java else 'catch(e)'
        message = 'e.getMessage()' if java else '(e as Error).message'
        yield LISTENER,'THROWING_LISTENER',error+'p.setListener(GLErrorListener.THROWING_LISTENER); try { '+call+' return "accepted"; } '+catch+' { return d.checks+"/"+'+message+'; }'
        yield GDX,'app',base+f'GLErrorListener.LOGGING_LISTENER.onError({code}); return d.log;'
        yield PROFILER,'setListener('+LISTENER+')',error+'p.setListener(null); try { '+call+' return -1; } '+catch+' { return d.checks; }'
        yield LISTENER,'onError(int)',base+f'try {{ GLErrorListener.THROWING_LISTENER.onError({code}); return "accepted"; }} '+catch+' { return '+message+'; }'


def begin_profile(java):
    yield ('static GLProfiler beginProfile(ProfileTrace d,int level) {' if java else
           'function beginProfile(d:ProfileTrace,level:number):GLProfiler {')
    yield 'd.prepare();\n'
    for level in LEVELS:
        yield f'Gdx.graphics.setGL{level}(level>={level}?d.driver():null);\n'
    yield ('Graphics service=Gdx.graphics;' if java else 'const service:Graphics=Gdx.graphics;')
    yield 'return new GLProfiler(service);}\n'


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

    yield from installed_calls(java)
    yield from lifecycle(java)


def cases():
    for i,(owner,sig,_) in enumerate(fixtures()): yield owner,sig,f'profileCase{i}()'


def helpers(language):
    java=language=='java'
    yield from begin_profile(java)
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
    (fixture/'ProfileTrace.java').write_text('package probes;\nimport com.badlogic.gdx.graphics.*; import com.badlogic.gdx.Gdx; import com.badlogic.gdx.Application;\n'+''.join(recorder(True)))
    (directory/'trace.ts').write_text(f'import {{Gdx}} from "{ROOT}/modules/gdx/game.c"; import {{GL32Calls}} from "{ROOT}/modules/gdx/gl.c";\nexport '+''.join(recorder(False)))
    (directory/'java.bindings').write_text('probes.ProfileTrace trace.ts\n')
    return 'import probes.ProfileTrace;\n'
