"""Compare real libGDX texture objects with a terminal recorder for GL calls."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.graphics.'
TEX = G+'Texture'
GL = G+'GLTexture'
DATA = G+'TextureData'
ONLY = G+'glutils.GLOnlyTextureData'
MATERIAL = G+'g3d.decals.DecalMaterial'
FILTER, WRAP = TEX+'$TextureFilter', TEX+'$TextureWrap'
GAME = [TEX, GL, DATA, ONLY]
IMPORTS = [(name,'game.c') for name in GAME] + [('com.badlogic.gdx.utils.reflect.ClassReflection', 'contracts.c')]
IMPORTS += [(name,'contracts.c') for name in (TEX+'.TextureFilter', TEX+'.TextureWrap', G+'g2d.TextureRegion', G+'g3d.decals.Decal')]
ALLOC = 'new GLOnlyTextureData(24,13,2,32856,6408,5121)'
START = 'var storage='+ALLOC+'; var t=new Texture(storage); '
BASE = START + 'GLTexture base=t; '


def storage():
    yield ONLY, '<init>(int,int,int,int,int,int)', 'var d='+ALLOC+'; d.consumeCustomData(34069); return trace.log;'
    for owner, typed in [(ONLY, 'GLOnlyTextureData'), (DATA, 'TextureData')]:
        for w,h,mip in [(37,29,1), (128,256,0)]:
            start = f'{typed} d=new GLOnlyTextureData({w},{h},{mip},6407,6407,5121); '
            for method in ('getWidth','getHeight','getFormat','getType','isPrepared','isManaged','useMipMaps'):
                suffix = '.name()' if method in ('getFormat','getType') else ''
                yield owner,method+'()',start+f'return d.{method}(){suffix};'
            yield owner,'prepare()',start+'d.prepare(); return d.isPrepared();'
            yield owner,'isPrepared()',start+'d.prepare(); d.consumeCustomData(3553); return d.isPrepared();'
            yield owner,'consumeCustomData(int)',start+'d.consumeCustomData(3553); return trace.log;'
        for op in ('consumePixmap','disposePixmap','prepare'):
            setup = 'd.prepare(); ' if op=='prepare' else ''
            yield owner,op+'()',start+setup+f'try {{ d.{op}(); return "returned"; }} catch (Exception e) {{ return e.getMessage(); }}'
    for prepared in ('', 'd.prepare(); '):
        for expr in ('trace.log','d.isPrepared()'):
            yield GL,f'uploadImageData(int,{DATA},int)','var d='+ALLOC+'; '+prepared+f'GLTexture.uploadImageData(34070,d,9); return {expr};'
    yield GL,f'uploadImageData(int,{DATA},int)','GLTexture.uploadImageData(3553,null,2); return trace.log;'


def lifecycle():
    for expr in ('trace.log','t.getTextureData()==storage','storage.isPrepared()', 't.getTextureObjectHandle()'):
        yield TEX, f'<init>({DATA})', START+'return '+expr+';'
    another = 'var next=new GLOnlyTextureData(65,44,0,6407,6407,5121); '
    reload = START+another+'t.setWrap(TextureWrap.Repeat,TextureWrap.MirroredRepeat); trace.log=""; t.load(next); '
    for expr in ('trace.log','storage!=t.getTextureData()', 'next==t.getTextureData()', 't.getWidth()', 't.getHeight()'):
        yield TEX,f'load({DATA})',reload+'return '+expr+';'
    yield TEX,'getTextureData()',START+'return t.getTextureData()==storage;'
    for name in ('getWidth','getHeight','getDepth','isManaged'):
        yield TEX,name+'()',START+'return t.'+name+'();'
        yield TEX,name+'()',reload+'return t.'+name+'();'
        yield GL,name+'()',BASE+'return base.'+name+'();'
    for calls in ('t.dispose();', 't.dispose(); t.dispose();'):
        for expr in ('trace.log','t.getTextureObjectHandle()', 't.getWidth()'):
            yield TEX, 'dispose()', START+'trace.log=""; '+calls+' return '+expr+';'
    yield GL,'glTarget',BASE+'return base.glTarget;'
    yield GL,'getTextureObjectHandle()',BASE+'return base.getTextureObjectHandle();'
    yield GL,'getTextureObjectHandle()',BASE+'t.dispose(); return base.getTextureObjectHandle();'
    for arg in ('','0','3','7'):
        yield GL,'bind(int)' if arg else 'bind()',BASE+f'trace.log=""; base.bind({arg}); return trace.log;'
    yield GL,'getMaxAnisotropicFilterLevel()',START+'return GLTexture.getMaxAnisotropicFilterLevel();'
    for name,params,args in [('setAnisotropicFilter','float','3.5f'), ('unsafeSetAnisotropicFilter','float','4'),
                             ('unsafeSetAnisotropicFilter','float,boolean','7,true')]:
        yield GL,f'{name}({params})',BASE+f'return base.{name}({args});'
        yield GL,'getAnisotropicFilter()',BASE+f'base.{name}({args}); return base.getAnisotropicFilter();'


def parameters():
    for token,kind,initial,selected,queries in [
        (FILTER,'Filter','Nearest',('MipMapLinearNearest','Linear'),('getMinFilter','getMagFilter')),
        (WRAP,'Wrap','ClampToEdge',('Repeat','MirroredRepeat'),('getUWrap','getVWrap'))]:
        prefix = 'Texture'+kind+'.'
        first,second = (prefix+key for key in selected)
        for method,force in [('set',''), ('unsafeSet',''), ('unsafeSet',',true'), ('unsafeSet',',false')]:
            sig = f'{method}{kind}({token},{token}'+(',boolean' if force else '')+')'
            for left,right in [(first,second), (prefix+initial,prefix+initial), (first,prefix+initial)]:
                call = f'base.{method}{kind}({left},{right}{force}); '
                yield GL,sig,BASE+'trace.log=""; '+call+call+'return trace.log;'
                for query in queries:
                    yield GL,query+'()',BASE+call+f'return base.{query}().name();'
            if method=='unsafeSet':
                yield GL,sig,BASE+f'trace.log=""; base.unsafeSet{kind}(null,{second}{force}); return trace.log;'


def material():
    start = START+'var r=new TextureRegion(); r.setTexture(t); '
    for alpha in ('true','false'):
        edit = start+f'var d=Decal.newDecal(r,{alpha}); trace.log=""; '
        yield MATERIAL,'set()',edit+'d.getMaterial().set(); return trace.log;'
        yield MATERIAL,'set()',edit+'d.setBlending(3,4); d.getMaterial().set(); return trace.log;'
        yield MATERIAL,'hashCode()',edit+f'var b=new TextureRegion(); b.setTexture(t); return d.getMaterial().hashCode()==Decal.newDecal(b,{alpha}).getMaterial().hashCode();'
        for tex in ('t','new Texture(storage)'):
            yield MATERIAL,'equals(java.lang.Object)',edit+f'var b=new TextureRegion(); b.setTexture({tex}); return d.getMaterial().equals(Decal.newDecal(b,{alpha}).getMaterial());'
    yield G+'g2d.TextureRegion',f'setTexture({TEX})',start+'return r.getTexture()==t;'


def fixtures():
    yield from storage()
    yield from lifecycle()
    yield from parameters()
    yield from material()


def type_checks():
    for owner in GAME:
        yield owner, '@type', 'textureIdentity'+owner.split('.')[-1]+'()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'textureCase{i}()'


def helpers(language):
    for owner,_,expr in type_checks():
        name = owner.split('.')[-1]
        is_data = owner in (DATA,ONLY)
        setup = 'var storage='+ALLOC+'; var t=new Texture('+ALLOC+'); '
        actual,other = ('storage','t') if is_data else ('t','storage')
        action = ('alias.prepare(); return storage.isPrepared();' if is_data else
                  'trace.log=""; alias.bind(4); return trace.log;')
        if language=='java':
            yield (f'static Object {expr} {{ var trace=new TextureTrace(); trace.prepare(); {setup}'
                   f'Object obj={actual}; Object foreign={other}; if(!(obj instanceof {name}) || foreign instanceof {name}) return "wrong type"; '
                   f'{name} alias=({name})obj; {action} }}\n')
        else:
            setup = setup.replace('var ', 'const ')
            yield (f'function {expr} {{ const trace=new TextureTrace(); trace.prepare(); {setup}'
                   f'const obj:unknown={actual}; if(!ClassReflection.isInstance({name},obj) || ClassReflection.isInstance({name},{other})) return "wrong type"; '
                   f'const alias=obj as {name}; {action} }}\n')
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object textureCase{i}() {{ var trace=new TextureTrace(); trace.prepare(); {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b','',body).replace('var ','const ').replace('catch (Exception e)','catch (e)').replace('e.getMessage()','(e as Error).message')
            body = re.sub(r'\b(GLTexture|TextureData|GLOnlyTextureData) (\w+)=',r'const \2:\1=',body)
            yield f'function textureCase{i}() {{ const trace=new TextureTrace(); trace.prepare(); {body} }}\n'


def imports(directory):
    directory = Path(directory)
    fixture = directory/'fixture'
    fixture.mkdir(exist_ok=True)
    (fixture/'TextureTrace.java').write_text('''package probes;
import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.graphics.GL20;
import com.badlogic.gdx.graphics.Color;
import com.badlogic.gdx.graphics.Texture;
import com.badlogic.gdx.graphics.g2d.Batch;
import com.badlogic.gdx.backends.headless.mock.graphics.MockGraphics;
public class TextureTrace {
    public String log="";
    /** Ordered batch calls, including state changes around container children. */
    public String events="";
    public Texture drawn;
    public com.badlogic.gdx.graphics.g2d.TextureRegion region;
    public float[] values;
    public float[] vertices;
    public int offset, count;
    void event(String name, float... numbers) {
        events+=name; for(float number:numbers) events+=","+Math.round((double)number*1000);
    }
    void matrix(String name, com.badlogic.gdx.math.Matrix4 m) {
        event(name,m.val[0],m.val[1],m.val[4],m.val[5],m.val[12],m.val[13]);
    }
    public Batch batch(Color tint) {
        var transform=new com.badlogic.gdx.math.Matrix4();
        return (Batch)java.lang.reflect.Proxy.newProxyInstance(Batch.class.getClassLoader(),new Class<?>[]{Batch.class},(p,m,a)->{
            switch(m.getName()) {
            case "getTransformMatrix": return transform;
            case "setTransformMatrix": transform.set((com.badlogic.gdx.math.Matrix4)a[0]); matrix("M",transform); return null;
            case "setProjectionMatrix": matrix("P",(com.badlogic.gdx.math.Matrix4)a[0]); return null;
            case "flush": case "begin": case "end": event("/"+m.getName()); return null;
            default: break;
            }
            if(m.getName().equals("getColor")) return tint;
            if(m.getName().equals("getPackedColor")) return tint.toFloatBits();
            if(m.getName().equals("setPackedColor")) { Color.abgr8888ToColor(tint,(Float)a[0]); return null; }
            if(m.getName().equals("setColor") && a.length==1) { tint.set((Color)a[0]); return null; }
            if(m.getName().equals("setColor") && a.length==4) {
                tint.set((Float)a[0],(Float)a[1],(Float)a[2],(Float)a[3]); return null;
            }
            if(!m.getName().equals("draw")) throw new AssertionError(m);
            if(a[0] instanceof com.badlogic.gdx.graphics.g2d.TextureRegion) {
                region=(com.badlogic.gdx.graphics.g2d.TextureRegion)a[0];
                values=new float[a.length-1];
                for(int i=1;i<a.length;i++) values[i-1]=(Float)a[i];
                event("D"+region.getRegionWidth()+":"+tint,values);
                return null;
            }
            if(a.length==9) {
                drawn=(Texture)a[0];
                log+="/"+tint.toString();
                for(int i=1;i<a.length;i++) log+=","+Math.round((Float)a[i]*10000);
                return null;
            }
            if(a.length!=4) throw new AssertionError(m);
            drawn=(Texture)a[0]; vertices=((float[])a[1]).clone(); offset=(Integer)a[2]; count=(Integer)a[3];
            event("V"+count,vertices[0],vertices[1]);
            return null;
        });
    }
    int next=23;
    public void prepare() {
        Gdx.graphics=new MockGraphics();
        Gdx.gl=Gdx.gl20=(GL20)java.lang.reflect.Proxy.newProxyInstance(GL20.class.getClassLoader(),new Class<?>[]{GL20.class},(p,m,a)->{
            switch(m.getName()) {
            case "glGenTexture": log+="glGenTexture"; return next++;
            case "glBindTexture": case "glTexImage2D": case "glTexParameteri": case "glActiveTexture":
            case "glDeleteTexture": case "glBlendFunc":
                log+=m.getName(); for(Object value:a) log+="/"+value; return null;
            default: throw new AssertionError(m);
            }
        });
    }
}
''')
    (directory/'textures.ts').write_text(f'import {{Color,NumberUtils}} from "{ROOT}/modules/gdx/color.c";\nimport {{Matrix4}} from "{ROOT}/modules/gdx/math.c";\nimport {{Gdx}} from "{ROOT}/modules/gdx/game.c";\n'+'''
export class TextureTrace {
    log="";
    events="";
    drawn:unknown=null;
    vertices:number[]=[];
    region:unknown=null;
    values:number[]=[];
    offset=-1;
    count=-1;
    event(name:string,numbers:number[]=[]){
        this.events+=name; for(const n of numbers)this.events+=","+Math.round(n*1000);
    }
    matrix(name:string,m:Matrix4){
        this.event(name,[m.val[0]!,m.val[1]!,m.val[4]!,m.val[5]!,m.val[12]!,m.val[13]!]);
    }
    batch(tint:any){
        const trace=this;
        const transform=new Matrix4();
        return {
            getTransformMatrix(){return transform;},
            setTransformMatrix(m:Matrix4){transform.set(m);trace.matrix("M",transform);},
            setProjectionMatrix(m:Matrix4){trace.matrix("P",m);},
            flush(){trace.event("/flush");},
            begin(){trace.event("/begin");},
            end(){trace.event("/end");},
            getColor(){return tint;},
            getPackedColor(){return tint.toFloatBits();},
            setPackedColor(bits:number){Color.abgr8888ToColor(tint,NumberUtils.floatToIntColor(bits));},
            setColor(r:any,g?:number,b?:number,a?:number){if(g===undefined)tint.set(r);else tint.set(r,g,b,a);},
            draw(texture:unknown,...args:any[]){
                if(args.length==8){
                    trace.drawn=texture;
                    trace.log+="/"+tint.toString();
                    for(const value of args)trace.log+=","+Math.round(value*10000);
                }else if(args.length==3){
                    trace.drawn=texture;trace.vertices=args[0].slice();trace.offset=args[1];trace.count=args[2];
                    trace.event("V"+trace.count,[trace.vertices[0]!,trace.vertices[1]!]);
                }else{
                    trace.region=texture;trace.values=args;
                    trace.event("D"+(texture as any).getRegionWidth()+":"+tint.toString(),args);
                }
            }
        };
    }
    next=23;
    prepare(){
        const trace=this;
        const gl={
            glGetString(key:number){if(key!=7939) throw new Error("unexpected query"); return "";},
            glGenTexture(){trace.log+="glGenTexture";return trace.next++;},
            glBindTexture(t:number,h:number){trace.log+="glBindTexture/"+t+"/"+h;},
            glActiveTexture(t:number){trace.log+="glActiveTexture/"+t;},
            glDeleteTexture(h:number){trace.log+="glDeleteTexture/"+h;},
            glBlendFunc(a:number,b:number){trace.log+="glBlendFunc/"+a+"/"+b;},
            glTexParameteri(t:number,key:number,n:number){trace.log+="glTexParameteri/"+t+"/"+key+"/"+n;},
            glTexImage2D(t:number,m:number,i:number,w:number,h:number,b:number,f:number,k:number,p:unknown){
                trace.log+="glTexImage2D/"+t+"/"+m+"/"+i+"/"+w+"/"+h+"/"+b+"/"+f+"/"+k+"/"+p;
            }
        } as any;
        Gdx.gl=gl; Gdx.gl20=gl;
    }
}
''')
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.TextureTrace textures.ts\n')
    return 'import probes.TextureTrace;\n', 'import {TextureTrace} from "./textures.ts";\n'
