"""Exercise GL program lifetime and parameters against libGDX's real ShaderProgram."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.graphics.'
MATH = 'com.badlogic.gdx.math.'
PROGRAM = G+'glutils.ShaderProgram'
APP = 'com.badlogic.gdx.Application'
STRING = 'java.lang.String'
IMPORTS = [(PROGRAM,'contracts.c'), (G+'Color','color.c'), (MATH+'Vector2','gdx.c'),
           (MATH+'Vector3','vector3.c'),(MATH+'Vector4','vector3.c'),(MATH+'Matrix3','math.c'),
           (MATH+'Matrix4','math.c'),('com.badlogic.gdx.utils.reflect.ClassReflection','contracts.c')]
NEW = 'var p=new ShaderProgram("vertex","fragment"); '
START = 'trace.prepare(0); '+NEW
ACTIVE = START+'trace.log=""; '


def lifecycle():
    ctor=f'<init>({STRING},{STRING})'
    for mode in range(6):
        setup=f'trace.prepare({mode}); '+NEW
        yield ctor,setup+'return trace.log;'
        for key in ('getHandle','isCompiled','getLog'):
            expr='trace.line(p.getLog())' if key=='getLog' else f'p.{key}()'
            yield key+'()',setup+'return '+expr+';'
    for args in ('null,"fragment"', '"vertex",null'):
        yield ctor,'trace.prepare(0); try { new ShaderProgram('+args+'); return "returned"; } catch(Exception e) { return e.getMessage(); }'
    for key in ('Vertex','Fragment'):
        setter='prepend'+key+'Code'
        for value in ('"prefix"','null'):
            setup=f'trace.prepare(0); ShaderProgram.{setter}={value}; '+NEW
            yield setter,setup+'return trace.log;'
            yield f'get{key}ShaderSource()',setup+f'return p.get{key}ShaderSource();'
    for op in ('begin','bind','end','dispose'):
        yield op+'()',ACTIVE+f'p.{op}(); return trace.log;'
    two=START+'var q=new ShaderProgram("v2","f2"); '
    for setup in (START,two,two+'p.dispose(); ',START+'p.dispose(); '):
        for op in ('getManagedStatus','getNumManagedShaderPrograms'):
            yield op+'()',setup+('return trace.status();' if op=='getManagedStatus' else f'return ShaderProgram.{op}();')
    yield 'dispose()',two+'q.dispose(); return trace.status();'
    yield f'clearAllShaderPrograms({APP})',two+'ShaderProgram.clearAllShaderPrograms(trace.app()); return trace.status();'
    for expr in ('p.getHandle()', 'q.getHandle()', 'ShaderProgram.getManagedStatus()', 'trace.log'):
        yield f'invalidateAllShaderPrograms({APP})',two+'trace.log=""; ShaderProgram.invalidateAllShaderPrograms(trace.app()); return '+expr.replace('ShaderProgram.getManagedStatus()', 'trace.status()')+';'


def symbols():
    for family,prefix in (('Attribute','a'), ('Uniform','u')):
        for i in (0,1):
            yield f'get{family}s()',START+f'return p.get{family}s()[{i}];'
        yield f'get{family}s()',START+f'var names=p.get{family}s(); names[0]="edited"; return p.get{family}s()[0];'
        for key in ('has'+family,'get'+family+'Location','get'+family+'Size','get'+family+'Type'):
            for name in (prefix+'0',prefix+'1','absent','later'):
                yield f'{key}({STRING})',START+f'return p.{key}("{name}");'
            act='p.fetchUniformLocation("absent",false); ' if prefix=='u' else 'p.enableVertexAttribute("absent"); '
            yield f'{key}({STRING})',START+act+f'return p.{key}("absent");'
    method=f'fetchUniformLocation({STRING},boolean)'
    for name in ('u0','later','absent'):
        for strict in ('true','false'):
            call=f'p.fetchUniformLocation("{name}",{strict})'
            for end in ('return '+call+';',call+'; '+call+'; return trace.log;'):
                yield method,ACTIVE+'try { '+end+' } catch(Exception e) {return e.getMessage();}'
    yield method,ACTIVE+'p.fetchUniformLocation("absent",false); return p.fetchUniformLocation("absent",true);'
    yield method,'trace.prepare(2); '+NEW+'try { return p.fetchUniformLocation("absent",true); } catch(Exception e) {return trace.line(e.getMessage());}'
    for strict in ('true','false'):
        yield 'pedantic',ACTIVE+'ShaderProgram.pedantic='+strict+'; try { p.setUniformi("absent",6); return trace.log; } catch(Exception e) {return e.getMessage();}'


def parameters():
    for kind,ident in ((STRING,'"later"'),('int','9')):
        for suffix,scalar,vals in [('i','int',('7','-9','11','13')),('f','float',('0.25f','-9.5f','11','13.75f'))]:
            for n in range(1,5):
                sig='setUniform'+suffix+'('+kind+(','+scalar)*n+')'
                yield sig,ACTIVE+f'p.setUniform{suffix}({ident},'+','.join(vals[:n])+'); return trace.log;'
                op=f'setUniform{n}{suffix}v'
                array='new '+scalar+'[]{'+','.join(vals*3)+'}'
                yield f'{op}({kind},{scalar}[],int,int)',ACTIVE+f'p.{op}({ident},{array},2,9); return trace.log;'
        for name,values in [('Vector2','1,2'),('Vector3','1,2,3'),('Vector4','1,2,3,4'),('Color','0.25f,0.5f,0.75f,1')]:
            value_type=(G if name=='Color' else MATH)+name
            yield f'setUniformf({kind},{value_type})',ACTIVE+f'p.setUniformf({ident},new {name}({values})); return trace.log;'
        for matrix in ('Matrix3','Matrix4'):
            for extra in ('',',true',',false'):
                sig=f'setUniformMatrix({kind},{MATH}{matrix}'+(',boolean' if extra else '')+')'
                yield sig,ACTIVE+f'var m=new {matrix}(); m.val[3]=8; p.setUniformMatrix({ident},m{extra}); return trace.log;'
        yield f'setUniformMatrix4fv({kind},float[],int,int)',ACTIVE+f'p.setUniformMatrix4fv({ident},new float[]{{'+','.join(str(i) for i in range(21))+'},2,19); return trace.log;'
    for kind,ident in ((STRING,'"later"'),(STRING,'"absent"'),(STRING,'"a1"'),('int','7'),('int','-1')):
        for op in ('enableVertexAttribute','disableVertexAttribute'):
            yield f'{op}({kind})',ACTIVE+f'p.{op}({ident}); p.{op}({ident}); return trace.log;'
        yield f'setVertexAttribute({kind},int,int,boolean,int,int)',ACTIVE+f'p.setVertexAttribute({ident},3,5126,true,20,8); return trace.log;'
        if kind==STRING:
            yield f'setAttributef({STRING},float,float,float,float)',ACTIVE+f'p.setAttributef({ident},0.5f,1,2,3); return trace.log;'


def fixtures():
    yield from lifecycle()
    yield from symbols()
    yield from parameters()


def type_checks():
    yield PROGRAM,'@type','shaderIdentity()'


def cases():
    yield from type_checks()
    for i,(method,_) in enumerate(fixtures()):
        yield PROGRAM,method,f'shaderCase{i}()'


def helpers(language):
    if language=='java':
        yield ('static Object shaderIdentity() {var trace=new ShaderTrace(); '+ACTIVE+
               'Object object=p; Object other=trace; if(!(object instanceof ShaderProgram) || other instanceof ShaderProgram) return "wrong class"; '
               'ShaderProgram alias=(ShaderProgram)object; alias.bind(); return trace.log;}\n')
    else:
        yield ('function shaderIdentity() {const trace=new ShaderTrace(); '+ACTIVE.replace('var ','const ')+
               'const object:unknown=p; if(!ClassReflection.isInstance(ShaderProgram,object) || ClassReflection.isInstance(ShaderProgram,trace)) return "wrong class"; '
               'const alias=object as ShaderProgram; alias.bind(); return trace.log;}\n')
    for i,(_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object shaderCase{i}() {{var trace=new ShaderTrace(); {body}}}\n'
        else:
            body=re.sub(r'(?<=\d)f\b','',body).replace('var ','const ').replace('catch(Exception e)','catch(e)').replace('e.getMessage()','(e as Error).message')
            body=re.sub(r'new (?:int|float)\[\]\{([^}]+)\}',r'[\1]',body)
            yield f'function shaderCase{i}() {{const trace=new ShaderTrace(); {body}}}\n'


def imports(directory):
    directory=Path(directory)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ShaderTrace shader-trace.ts\n')
    (directory/'shader-trace.ts').write_text(driver_source())
    return 'import probes.ShaderTrace;\n', 'import {ShaderTrace} from "./shader-trace.ts";\n'


def driver_source():
    """Build an explicit GL20 sink with independent replies to status queries."""
    methods = {
        'glCreateShader': 'return failure==1?0:++trace.stage;',
        'glGetShaderiv': 'a[2].put(0,failure==2 || (failure==3 && a[0]==42) ? 0:1);',
        'glGetShaderInfoLog': 'return "bad stage "+a[0];',
        'glCreateProgram': 'return failure==4?0:++trace.program;',
        'glGetProgramiv': 'if(a[1]==35714) a[2].put(0,failure==5?0:1); else if(a[1]==35718 || a[1]==35721) a[2].put(0,2); else throw new Error("unknown query");',
        'glGetProgramInfoLog': 'return failure==5?"bad link":"linked";',
    }
    for family,prefix,kind,location in [('Uniform','u',35666,10),('Attrib','a',35664,20)]:
        methods['glGetActive'+family]=f'a[2].put(0,1+a[1]); a[3].put(0,{kind}+a[1]); return "{prefix}"+a[1];'
        methods['glGet'+family+'Location']=f'return a[1]=="absent"?-1:{location}+(a[1]=="u0" || a[1]=="a0"?0:a[1]=="later"?7:1);'
    for name in ('ShaderSource','CompileShader','AttachShader','LinkProgram','UseProgram','DeleteShader','DeleteProgram',
                 'EnableVertexAttribArray','DisableVertexAttribArray','VertexAttribPointer','VertexAttrib4f','UniformMatrix3fv','UniformMatrix4fv'):
        methods['gl'+name]=''
    for n in range(1,5):
        for suffix in ('f','i','fv','iv'):
            methods[f'glUniform{n}{suffix}']=''
    driver=[]
    for name,reply in methods.items():
        float_start = 1 if name.endswith('f') else 100
        factor = 4 if name.endswith('fv') else 1
        driver.append(f'{name}(...a:any[]){{ trace.record("{name}",a,{float_start},{factor}); {reply} }}')
    return (f'import {{Gdx}} from "{ROOT}/modules/gdx/game.c";\n'
            f'import {{ShaderProgram}} from "{ROOT}/modules/gdx/contracts.c";\n'+r'''
export class ShaderTrace {
    log="";
    stage=40;
    program=70;
    app(){return Gdx.app;}
    held=0;
    sum():number{ let n=0; for(const word of ShaderProgram.getManagedStatus().split(' ')) if(word!=='' && !isNaN(Number(word))) n+=Number(word); return n; }
    status():string{ return ShaderProgram.getManagedStatus().startsWith('Managed shaders/app: { ')+'/'+(this.sum()-this.held); }
    line(s:string){return s.split("\n").join("|");}
    record(name:string,args:any[],floatStart:number,factor:number){
        this.log+=name;
        for(let i=0;i<args.length;i++){
            const value=args[i];
            if(Array.isArray(value)){
                this.log+="/[";
                for(let j=0;j<value.length;j++) this.log+=(value[j]*factor)+",";
                this.log+="]";
            } else if(typeof value!="object") this.log+="/"+(i>=floatStart?value*4:value);
        }
    }
    prepare(failure:number){
        if(Gdx.app==null) Gdx.app={error(tag:string,message:string){throw new Error(message);}} as any;
        ShaderProgram.clearAllShaderPrograms(Gdx.app); this.held=this.sum();
        ShaderProgram.pedantic=true;
        ShaderProgram.prependVertexCode="";
        ShaderProgram.prependFragmentCode="";
        const trace=this;
        const driver={
''' + ',\n'.join(driver) + '''
        } as any;
        Gdx.gl=driver; Gdx.gl20=driver;
    }
}
''')
