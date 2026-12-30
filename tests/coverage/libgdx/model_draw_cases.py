"""3D shaders, render state, model batches and model builders on the JVM and ZX."""
import re
from pathlib import Path

from label_cases import ts as convert

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.graphics.'
D = G+'g3d.'
U = D+'utils.'
S = D+'shaders.'
SH = U+'shapebuilders.'
SHADERS = ('BaseShader', 'DefaultShader', 'DepthShader')
NESTED = {'Setter': 'BaseShader$', 'GlobalSetter': 'BaseShader$', 'LocalSetter': 'BaseShader$', 'Setters': 'DefaultShader$', 'Bones': 'DefaultShader$Setters$', 'ACubemap': 'DefaultShader$Setters$'}
UTILS = ('TextureBinder', 'DefaultTextureBinder', 'RenderContext', 'ShaderProvider', 'BaseShaderProvider', 'DefaultShaderProvider', 'DepthShaderProvider', 'RenderableSorter', 'DefaultRenderableSorter', 'ShapeCache', 'ModelBuilder')
CORE = ('Shader', 'RenderableProvider', 'ModelBatch', 'ModelCache')
CACHE = ('MeshPool', 'Sorter', 'SimpleMeshPool', 'TightMeshPool')
SHAPES = ('BaseShapeBuilder', 'FrustumShapeBuilder', 'RenderableShapeBuilder')
OWNERS = {**{n: S+n for n in SHADERS}, **{n: S+p+n for n, p in NESTED.items()}, **{n: U+n for n in UTILS}, **{n: D+n for n in CORE}, **{n: D+'ModelCache$'+n for n in CACHE}, **{n: SH+n for n in SHAPES}}
EXPORTS = tuple(OWNERS)
OLD_SHAPES = ('PatchShapeBuilder', 'BoxShapeBuilder', 'SphereShapeBuilder', 'EllipseShapeBuilder', 'CylinderShapeBuilder', 'ConeShapeBuilder', 'CapsuleShapeBuilder', 'ArrowShapeBuilder')
ARR = 'com.badlogic.gdx.utils.Array'
POOL = 'com.badlogic.gdx.utils.Pool'
CAM = G+'Camera'
REN = D+'Renderable'
MAT = D+'Material'
PROG = G+'glutils.ShaderProgram'
FILE = 'com.badlogic.gdx.files.FileHandle'
START = 'var g=new ModelTrace(); g.begin(); '
END = ' g.end(); return g.out();'
FAIL = 'catch(Exception e) { g.log+="!"+g.fault(e); }'


def safe(body):
    return f'try {{ {body} }} {FAIL} '


def binders():
    owner = U+'DefaultTextureBinder'
    for field in ('ROUNDROBIN', 'LRU', 'MAX_GLES_UNITS'):
        yield owner, field, START+f'g.log+=DefaultTextureBinder.{field};'+END
    for args, ctor in (('0', '(int)'), ('1', '(int)'), ('0,2', '(int,int)'), ('1,3', '(int,int)'), ('0,1,3', '(int,int,int)'), ('1,1,3', '(int,int,int)'), ('1,0,-1', '(int,int,int)'), ('0,14,3', '(int,int,int)'), ('1,-1,3', '(int,int,int)')):
        yield owner, '<init>'+ctor, START+safe(f'var b=new DefaultTextureBinder({args}); g.log+=b.getBindCount();')+END
    for args in ('0', '1', '0,1,3', '1,1,3', '1,2,1', '0,2,1', '0,5,0'):
        make = START+f'var b=new DefaultTextureBinder({args}); g.log=""; '
        order = 'for (int i:new int[]{0,1,0,2,3,1,1,0}) g.log+="="+b.bind(g.paint(i))+";"; g.log+=b.getBindCount()+"/"+b.getReuseCount();'
        described = order.replace('b.bind(g.paint(i))', 'b.bind(g.texture(i))')
        for method, body in (('bind(com.badlogic.gdx.graphics.GLTexture)', order), (f'bind({U}TextureDescriptor)', described),
                             ('begin()', order+'b.begin(); '+order), ('end()', order+'g.log=""; b.end();'), ('getBindCount()', order), ('getReuseCount()', order),
                             ('resetCounts()', order+'b.resetCounts(); g.log+="/"+b.getBindCount()+"/"+b.getReuseCount(); b.bind(g.paint(0)); g.log+="/"+b.getBindCount()+"/"+b.getReuseCount();')):
            yield owner, method, make+safe(body)+END
            yield U+'TextureBinder', method, make.replace('var b=', 'TextureBinder b=')+safe(body)+END


def contexts():
    owner = U+'RenderContext'
    make = START+'var b=new DefaultTextureBinder(0); var c=new RenderContext(b); g.log=""; '
    run = 'c.begin(); '
    yield owner, '<init>('+U+'TextureBinder)', make+'g.log+=c.textureBinder==b;'+END
    yield owner, 'textureBinder', make+'g.log+=(c.textureBinder==b)+"/"+c.textureBinder.getBindCount();'+END
    yield owner, 'begin()', make+run+'b.bind(g.paint(0)); c.setBlending(true,1,2); c.begin();'+END
    calls = {
        'setDepthMask(boolean)': ('c.setDepthMask(true);', 'c.setDepthMask(false); c.setDepthMask(false); c.setDepthMask(true);', 'c.setDepthMask(false);'),
        'setDepthTest(int)': ('c.setDepthTest(515);', 'c.setDepthTest(515); c.setDepthTest(515); c.setDepthTest(513);', 'c.setDepthTest(515); c.setDepthTest(0); c.setDepthTest(515);', 'c.setDepthTest(0);'),
        'setDepthTest(int,float,float)': ('c.setDepthTest(515,0.25f,0.5f);', 'c.setDepthTest(515,0,1); c.setDepthTest(515,0.5f,1); c.setDepthTest(513,0.5f,1); c.setDepthTest(513);', 'c.setDepthTest(0,0.5f,1); c.setDepthTest(515,0.5f,1);'),
        'setBlending(boolean,int,int)': ('c.setBlending(true,770,771);', 'c.setBlending(true,770,771); c.setBlending(true,770,771); c.setBlending(false,1,1); c.setBlending(true,1,1);', 'c.setBlending(false,1,2);'),
        'setBlending(boolean,int,int,int,int)': ('c.setBlending(true,770,771,1,0);', 'c.setBlending(true,770,771,1,0); c.setBlending(true,770,771,1,1); c.setBlending(true,770,771);'),
        'setCullFace(int)': ('c.setCullFace(1029);', 'c.setCullFace(1029); c.setCullFace(1029); c.setCullFace(1028); c.setCullFace(1032); c.setCullFace(0);', 'c.setCullFace(7); c.setCullFace(-1);'),
    }
    for method, bodies in calls.items():
        for body in bodies:
            yield owner, method, make+run+body+END
            yield owner, 'end()', make+run+body+' g.log=""; c.end(); c.end();'+END
            yield owner, method, make+body+END


CAMERA = 'var cam=g.camera(); '
CONTEXT = 'var c=new RenderContext(new DefaultTextureBinder(0)); c.begin(); '
MODEL = 'var mb=new ModelBuilder(); '
BOX = MODEL+'var box=mb.createBox(2,3,4,g.material("plain"),9); var inst=new ModelInstance(box,1,2,3); var r=inst.getRenderable(new Renderable()); '
PLAIN = '"attribute vec3 a_position;\\nuniform mat4 u_projTrans;\\nuniform vec4 u_tint;","uniform sampler2D u_map;\\nuniform float u_f;\\nuniform vec2 u_f2;\\nuniform vec3 u_f3;\\nuniform int u_i;\\nuniform ivec2 u_i2;\\nuniform ivec3 u_i3;\\nuniform ivec4 u_i4;\\nuniform mat3 u_normal;\\nuniform mat4 u_world;"'


def base():
    owner = S+'BaseShader'
    make = START+CAMERA+CONTEXT+BOX+f'var s=g.base(); var p=new ShaderProgram({PLAIN}); g.log=""; '
    names = ('u_f', 'u_f2', 'u_f3', 'u_tint', 'u_i', 'u_i2', 'u_i3', 'u_i4', 'u_map', 'u_normal', 'u_world', 'u_none')
    ids = 'int id=s.register("NAME"); '
    ready = 's.init(p,r); g.log=""; s.begin(cam,c); '
    yield owner, '<init>()', make+'g.log+=(s.program==null)+"/"+(s.context==null)+"/"+(s.camera==null);'+END
    done = 'g.log+=(s.program==p)+"/"+(s.context==c)+"/"+(s.camera==cam);'
    for field in ('program', 'context', 'camera'):
        yield owner, field, make+ready+done+' s.end(); '+done+END
    for method, args, name in (
            ('float', '1.5f', 'u_f'), ('float', '-2', 'u_f'), ('float,float', '1.5f,2', 'u_f2'), ('float,float,float', '1,2,3', 'u_f3'), ('float,float,float,float', '1,2,3,4.5f', 'u_tint'),
            ('int', '7', 'u_i'), ('int,int', '7,8', 'u_i2'), ('int,int,int', '7,8,9', 'u_i3'), ('int,int,int,int', '7,8,9,-10', 'u_i4'), ('int', '3', 'u_map'),
            ('com.badlogic.gdx.math.Matrix4', 'cam.view', 'u_world'), ('com.badlogic.gdx.math.Matrix3', 'g.turn(cam)', 'u_normal'),
            ('com.badlogic.gdx.math.Vector2', 'new Vector2(1,2.5f)', 'u_f2'), ('com.badlogic.gdx.math.Vector3', 'new Vector3(1,2.5f,3)', 'u_f3'), (G+'Color', 'new Color(1,0.5f,0.25f,1)', 'u_tint'),
            (U+'TextureDescriptor', 'g.texture(1)', 'u_map'), (G+'GLTexture', 'g.paint(1)', 'u_map')):
        for used in (name, 'u_none'):
            yield owner, f'set(int,{method})', make+ids.replace('NAME', used)+ready+f'g.log+="="+s.set(id,{args});'+END
    every = ' '.join(f's.register("{n}");' for n in names)
    for method, body in (('getUniformID(java.lang.String)', 'g.log+=s.getUniformID("u_f2")+"/"+s.getUniformID("u_none")+"/"+s.getUniformID("zz");'), ('getUniformAlias(int)', 'g.log+=s.getUniformAlias(0)+"/"+s.getUniformAlias(3);'),
                         ('loc(int)', 'for (int i=-1;i<13;i++) g.log+=s.loc(i)+"/";'), ('has(int)', 'for (int i=-1;i<13;i++) g.log+=s.has(i)+"/";')):
        yield owner, method, make+every+'s.init(p,r); '+body+END
        yield owner, method, make+every+safe(body)+END
    registers = {
        'java.lang.String': 's.register("u_f")', S+'BaseShader$Uniform': 's.register(new Uniform("u_f"))',
        'java.lang.String,'+S+'BaseShader$Validator': 's.register("u_f",g.validator("v",VALID))', 'java.lang.String,'+S+'BaseShader$Setter': 's.register("u_f",g.setter("one",GLOBAL))',
        S+'BaseShader$Uniform,'+S+'BaseShader$Setter': 's.register(new Uniform("u_f",9),g.setter("one",GLOBAL))',
        'java.lang.String,'+S+'BaseShader$Validator,'+S+'BaseShader$Setter': 's.register("u_f",g.validator("v",VALID),g.setter("one",GLOBAL))'}
    for args, call in registers.items():
        for valid in ('true', 'false') if 'VALID' in call else ('',):
            for scope in ('true', 'false') if 'GLOBAL' in call else ('',):
                body = 'g.log+="="+'+call.replace('VALID', valid).replace('GLOBAL', scope)+'+";"; g.log+=s.register("u_f3",g.setter("two",false))+"/"+s.register("u_f")+";"; '
                yield owner, f'register({args})', make+body+'s.init(p,r); s.begin(cam,c); s.render(r); s.render(r); s.end();'+END
        yield owner, f'register({args})', make+ready+safe(call.replace('VALID', 'true').replace('GLOBAL', 'true')+';')+END
    both = 's.register("u_f",g.setter("one",true)); s.register("u_f3",g.setter("two",false)); s.register("u_none",g.setter("three",false)); '
    flow = make+both+'s.init(p,r); g.log=""; '
    yield owner, f'init({PROG},{REN})', make+both+safe('s.init(p,r); s.init(p,r);')+END
    yield owner, f'init({PROG},{REN})', make+both+safe('s.init(g.broken(),r);')+END
    yield owner, f'init({PROG},{REN})', make+'s.register("u_f",g.validator("v",true),null); s.init(p,null); g.log+=s.loc(0);'+END
    yield owner, f'begin({CAM},{U}RenderContext)', flow+'s.begin(cam,c);'+END
    yield owner, f'render({REN})', flow+'s.begin(cam,c); s.render(r);'+END
    yield owner, f'render({REN},{D}Attributes)', flow+'s.begin(cam,c); s.render(r,new Attributes()); s.render(r,r.material);'+END
    yield owner, 'end()', flow+'s.begin(cam,c); s.render(r); g.log=""; s.end(); s.end();'+END
    yield owner, 'dispose()', flow+'s.begin(cam,c); s.end(); g.log=""; s.dispose(); g.log+=s.program==null;'+END
    for name, scope in (('GlobalSetter', 'true'), ('LocalSetter', 'false')):
        body = make+f'var t=g.setter("x",{scope}); g.log+=t.isGlobal(s,0)+"/"+(t instanceof {name});'+END
        yield S+'BaseShader$'+name, '<init>()', body
        yield S+'BaseShader$'+name, 'isGlobal('+S+'BaseShader,int)', body
        yield S+'BaseShader$Setter', 'isGlobal('+S+'BaseShader,int)', body
        yield S+'BaseShader$Setter', f'set({S}BaseShader,int,{REN},{D}Attributes)', make+f'var t=g.setter("x",{scope}); t.set(s,4,r,r.material);'+END


GLOBALS = ('projTrans', 'viewTrans', 'projViewTrans', 'cameraPosition', 'cameraDirection', 'cameraUp', 'cameraNearFar')
LOCALS = ('worldTrans', 'viewWorldTrans', 'projViewWorldTrans', 'normalMatrix', 'shininess', 'diffuseColor', 'diffuseTexture', 'diffuseUVTransform', 'specularColor', 'specularTexture', 'specularUVTransform', 'emissiveColor', 'emissiveTexture', 'emissiveUVTransform', 'reflectionColor', 'reflectionTexture', 'reflectionUVTransform', 'normalTexture', 'normalUVTransform', 'ambientTexture', 'ambientUVTransform', 'environmentCubemap')


def setters():
    owner = S+'DefaultShader$Setters'
    kinds = {'Trans': 'mat4', 'Matrix': 'mat3', 'Color': 'vec4', 'Texture': 'sampler2D', 'UVTransform': 'vec4', 'Cubemap': 'samplerCube', 'shininess': 'float', 'cameraNearFar': 'vec2', 'cameraPosition': 'vec4', 'cameraDirection': 'vec3', 'cameraUp': 'vec3'}
    yield owner, '<init>()', START+'g.log+=new Setters() instanceof Setters;'+END
    for name in GLOBALS+LOCALS:
        kind = next(value for key, value in kinds.items() if name.endswith(key))
        for material in ('rich', 'plain'):
            make = START+CAMERA+CONTEXT+BOX.replace('"plain"', f'"{material}"')+f'var s=g.base(); var p=new ShaderProgram("attribute vec3 a_position;\\nuniform {kind} u_x;","void main;"); g.log=""; int id=s.register("u_x"); s.init(p,r); s.begin(cam,c); g.log=""; '
            yield owner, name, make+f'g.log+=Setters.{name}.isGlobal(s,id)+"="; '+safe(f'Setters.{name}.set(s,id,r,r.material);')+END
    make = START+CAMERA+CONTEXT+BOX+'var s=g.base(); var p=new ShaderProgram("attribute vec3 a_position;\\nuniform KIND u_x[4];","void main;"); g.log=""; int id=s.register("u_x"); s.init(p,r); s.begin(cam,c); g.log=""; '
    bones = make.replace('KIND', 'mat4')+'var t=new Bones(2); '
    owner = S+'DefaultShader$Setters$Bones'
    yield owner, '<init>(int)', bones+'g.log+=t.bones.length+"/"+t.isGlobal(s,id);'+END
    yield owner, 'bones', bones+'g.log+=t.bones.length; t.set(s,id,r,r.material); for (int i=0;i<32;i++) g.log+="/"+g.n(t.bones[i]);'+END
    for some in ('new Matrix4[]{new Matrix4().setToTranslation(1,2,3)}', 'new Matrix4[]{null,g.view(cam)}', 'new Matrix4[]{g.view(cam),new Matrix4(),new Matrix4()}'):
        yield owner, f'set({S}BaseShader,int,{REN},{D}Attributes)', bones+f'r.bones={some}; t.set(s,id,r,r.material);'+END
    owner = S+'DefaultShader$Setters$ACubemap'
    cube = make.replace('KIND', 'vec3')
    yield owner, '<init>(int,int)', cube+'var t=new ACubemap(1,2); g.log+=t.isGlobal(s,id);'+END
    for field in ('dirLightsOffset', 'pointLightsOffset'):
        yield owner, field, cube+f'var t=new ACubemap(1,2); g.log+=t.{field};'+END
    for args in ('0,0', '1,0', '1,1', '9,9'):
        for env in ('null', 'g.environment()'):
            yield owner, f'set({S}BaseShader,int,{REN},{D}Attributes)', cube+f'var t=new ACubemap({args}); r.environment={env}; t.set(s,id,r,g.all(r));'+END


def shader_kinds():
    fields = ('projTrans', 'viewTrans', 'projViewTrans', 'cameraPosition', 'cameraDirection', 'cameraUp', 'cameraNearFar', 'time', 'worldTrans', 'viewWorldTrans', 'projViewWorldTrans', 'normalMatrix', 'bones', 'shininess', 'opacity', 'diffuseColor', 'diffuseTexture', 'diffuseUVTransform', 'specularColor', 'specularTexture', 'specularUVTransform', 'emissiveColor', 'emissiveTexture', 'emissiveUVTransform', 'reflectionColor', 'reflectionTexture', 'reflectionUVTransform', 'normalTexture', 'normalUVTransform', 'ambientTexture', 'ambientUVTransform', 'alphaTest')
    for name, config in (('DefaultShader', 'new Config()'), ('DepthShader', 'g.depth()')):
        owner = S+name
        cfg = S+('DefaultShader' if name == 'DefaultShader' else 'DepthShader')+'$Config'
        scene = START+CAMERA+CONTEXT+BOX
        for material in ('plain', 'rich', 'glass'):
            for env in ('null', 'g.environment()'):
                for usage in ('9', '1|2|8|16|128|256', '1|4'):
                    make = START+CAMERA+CONTEXT+BOX.replace('"plain"', f'"{material}"').replace(',9)', f',{usage})')+f'r.environment={env}; '
                    flow = make+f'var f={config}; '+safe(f'g.log+={name}.createPrefix(r,f); var s=new {name}(r,f); g.log=""; s.init(); g.log+="#"; s.begin(cam,c); s.render(r); s.render(r); s.end(); s.dispose();')+END
                    if name == 'DepthShader' and material == 'rich':
                        flow = flow.replace('var s=', 'f.numBones=0; f.depthBufferOnly=true; f.defaultAlphaTest=0.25f; var s=')
                    yield owner, 'init()' if name == 'DefaultShader' else f'<init>({REN},{cfg})', flow
                    yield owner, f'createPrefix({REN},{cfg})', make+f'g.log+={name}.createPrefix(r,{config});'+END
                    yield owner, f'render({REN},{D}Attributes)', make+safe(f'var s=new {name}(r,{config}); s.init(); s.begin(cam,c); g.log=""; s.render(r,g.all(r));')+END
        for ctor, args in ((f'({REN})', 'r'), (f'({REN},{cfg})', 'r,f'), (f'({REN},{cfg},java.lang.String)', 'r,f,"#define X\\n"'), (f'({REN},{cfg},java.lang.String,java.lang.String,java.lang.String)', f'r,f,"#define X\\n",{PLAIN}'), (f'({REN},{cfg},{PROG})', f'r,f,new ShaderProgram({PLAIN})')):
            for tweak in ('', 'f.numDirectionalLights=0; f.numPointLights=0; f.defaultCullFace=0; f.defaultDepthFunc=513;', 'f.vertexShader="attribute vec3 a_position;"; f.fragmentShader="uniform float u_opacity;"; f.numBones=0;'):
                yield owner, '<init>'+ctor, scope(scene, f'var f={config}; {tweak} '+safe(f'var s=new {name}({args}); s.init(); g.log+="#"; s.begin(cam,c); s.render(r); s.end();'))
        for one, two in (('9', '1|8|16'), ('1', '9'), ('9', '9')):
            for first, second in (('plain', 'plain'), ('plain', 'glass'), ('rich', 'plain'), ('glass', 'rich')):
                for env in ('null', 'g.environment()'):
                    yield owner, f'canRender({REN})', scope(START+MODEL, f'var a=mb.createBox(1,1,1,g.material("{first}"),{one}); var b=mb.createBox(1,1,1,g.material("{second}"),{two}); var r=new ModelInstance(a).getRenderable(new Renderable()); r.environment={env}; var o=new ModelInstance(b).getRenderable(new Renderable()); var s=new {name}(r,{config}); g.log=""; g.log+=s.canRender(r)+"/"+s.canRender(o); o.environment=g.environment(); g.log+="/"+s.canRender(o);')
        yield owner, f'begin({CAM},{U}RenderContext)', scope(scene, f'var s=new {name}(r); s.init(); g.log=""; s.begin(cam,c); g.log+=(s.camera==cam)+"/"+(s.context==c);')
        yield owner, 'end()', scope(scene, f'var s=new {name}(r); s.init(); s.begin(cam,c); s.render(r); g.log=""; s.end();')
        for part in ('Vertex', 'Fragment'):
            yield owner, f'getDefault{part}Shader()', START+f'g.log+={name}.getDefault{part}Shader();'+END
    owner = S+'DefaultShader'
    for name in fields:
        yield owner, 'u_'+name, scope(START+CAMERA+CONTEXT+BOX, f'var s=new DefaultShader(r); g.log=""; g.log+=s.u_{name}; if (s.u_{name}>=0) g.log+="/"+s.getUniformAlias(s.u_{name}); s.init(); g.log+="/"+s.has(s.u_{name});')
    same = START+CAMERA+CONTEXT+BOX+'var s=new DefaultShader(r); var o=new DefaultShader(r); g.log=""; '
    yield owner, 'compareTo('+D+'Shader)', same+'g.log+=s.compareTo(o)+"/"+s.compareTo(s)+"/"+s.compareTo(null);'+END
    yield owner, 'equals('+S+'DefaultShader)', same+'g.log+=s.equals(o)+"/"+s.equals(s);'+END
    yield owner, 'equals(java.lang.Object)', same+'g.log+=s.equals((Object)null)+"/"+s.equals((Object)r)+"/"+s.equals((Object)o);'+END
    yield owner, 'dispose()', same+'s.init(); g.log=""; s.dispose(); g.log+=s.program==null;'+END
    for prop, usual, call in (('CullFace', '1029', 'cullFace'), ('DepthFunc', '515', 'depthFunc')):
        yield owner, 'default'+prop, START+f'g.log+=DefaultShader.default{prop}; DefaultShader.default{prop}=1; g.log+="/"+DefaultShader.default{prop}; DefaultShader.default{prop}={usual};'+END
        yield owner, f'getDefault{prop}()', same+f'g.log+=s.getDefault{prop}(); DefaultShader.default{prop}=1; g.log+="/"+s.getDefault{prop}(); DefaultShader.default{prop}={usual};'+END
        yield owner, f'setDefault{prop}(int)', same+f's.setDefault{prop}(0); g.log+=s.getDefault{prop}(); s.init(); s.begin(cam,c); s.render(r); g.log+=s.getDefault{prop}();'+END
    owner = S+'DepthShader'
    for skin in ('2', '6'):
        yield owner, 'numBones', scope(START+BOX, f'var f=g.depth(); f.numBones={skin}; var s=new DepthShader(r,f); g.log=""; g.log+=s.numBones; r.bones=new Matrix4[]{{new Matrix4()}}; var o=new DepthShader(r,f); g.log+="/"+o.numBones;')
    owner = S+'DepthShader$Config'
    for ctor, args in (('()', ''), ('(java.lang.String,java.lang.String)', '"a","b"')):
        yield owner, '<init>'+ctor, START+f'var f=g.depth({args}); g.log+=f.numBones+"/"+f.defaultCullFace+"/"+f.vertexShader+"/"+f.fragmentShader;'+END
    yield owner, 'depthBufferOnly', START+'var f=g.depth(); g.log+=f.depthBufferOnly; f.depthBufferOnly=true; g.log+=f.depthBufferOnly;'+END
    yield owner, 'defaultAlphaTest', START+'var f=g.depth(); g.log+=g.n(f.defaultAlphaTest); f.defaultAlphaTest=0.25f; g.log+=g.n(f.defaultAlphaTest);'+END


def scope(start, body):
    return start+body+END


def providers():
    make = START+CAMERA+CONTEXT+BOX
    look = 'var a=q.getShader(r); var b=q.getShader(r); g.log+=";"+(a==b)+"/"+(a.canRender(r)); r.shader=a; g.log+="/"+(q.getShader(r)==a); g.log+=";"; q.dispose(); r.shader=null; g.log+=q.getShader(r)==a;'
    for name, config in (('DefaultShaderProvider', 'new Config()'), ('DepthShaderProvider', 'g.depth()')):
        cfg = S+('DefaultShader' if name[2] == 'f' else 'DepthShader')+'$Config'
        texts = '"attribute vec3 a_position;","uniform float u_f;"'
        for ctor, args in (('()', ''), (f'({cfg})', config), ('(java.lang.String,java.lang.String)', texts), (f'({FILE},{FILE})', 'g.file("attribute vec3 a_position;"),g.file("uniform float u_f;")')):
            yield U+name, '<init>'+ctor, make+f'var q=new {name}({args}); '+look+END
            yield U+name, 'config', make+f'var q=new {name}({args}); g.log=""; g.log+=q.config.vertexShader+"/"+q.config.fragmentShader+"/"+q.config.numBones; q.config.numBones=3; g.log+="/"+q.config.numBones;'+END
        yield U+name, f'<init>({cfg})', make+f'var f={config}; f.numBones=1; var q=new {name}(f); g.log+=q.config==f;'+END
    for kind in ('ShaderProvider', 'BaseShaderProvider'):
        for method, body in ((f'getShader({REN})', look), ('dispose()', 'q.getShader(r); g.log=""; q.dispose(); q.dispose();'), ('<init>()', look)):
            if kind[0] == 'S' and method != f'getShader({REN})':
                continue
            yield U+kind, method, make+f'{kind} q=g.provider(true); '+body+END
        yield U+kind, f'getShader({REN})', make+f'{kind} q=g.provider(false); '+safe('q.getShader(r);')+END
    face = D+'Shader'
    calls = (('init()', 's.init();'), (f'canRender({REN})', 'g.log+=s.canRender(r);'), (f'begin({CAM},{U}RenderContext)', 's.init(); s.begin(cam,c);'), (f'render({REN})', 's.init(); s.begin(cam,c); s.render(r);'), ('end()', 's.init(); s.begin(cam,c); s.end();'), (f'compareTo({D}Shader)', 'g.log+=s.compareTo(s);'))
    for method, body in calls:
        yield face, method, make+'Shader s=new DefaultShader(r); g.log=""; '+body+END
        yield face, method, make+'Shader s=g.echo("own",true); g.log=""; '+body+END


ITEMS = MODEL+'var one=new ModelInstance(mb.createBox(1,1,1,g.material("plain"),9),0,0,1); var two=new ModelInstance(mb.createBox(2,2,2,g.material("glass"),9),0,0,-5); var three=new ModelInstance(mb.createSphere(1,2,1,4,3,g.material("other"),9),3,0,0); '


def sorters():
    make = START+CAMERA+ITEMS+'var a=one.getRenderable(new Renderable()); var b=two.getRenderable(new Renderable()); var d=three.getRenderable(new Renderable()); a.userData="a"; b.userData="b"; d.userData="d"; g.log=""; '
    fill = 'var list=new Array<Renderable>(); list.add(b); list.add(a); list.add(d); '
    show = 'for (int i=0;i<list.size;i++) g.log+=list.get(i).userData+"/";'
    for owner, name in ((U+'DefaultRenderableSorter', 'DefaultRenderableSorter'), (D+'ModelCache$Sorter', 'Sorter')):
        yield owner, '<init>()', make+f'var s=new {name}(); '+fill+'s.sort(cam,list); '+show+END
        for change in ('', 'b.meshPart.center.set(1,2,3); a.worldTransform.scl(2);', 'd.meshPart.center.set(0,0,4); d.worldTransform.rotate(0,1,0,90);', 'a.meshPart.primitiveType=1; a.material=d.material;', 'cam.position.set(0,0,-9);'):
            yield owner, f'sort({CAM},{ARR})', make+f'var s=new {name}(); '+fill+change+'s.sort(cam,list); '+show+END
            yield owner, f'compare({REN},{REN})', make+f'var s=new {name}(); '+fill+change+'s.sort(cam,list); g.log+=Integer.signum(s.compare(a,b))+"/"+Integer.signum(s.compare(b,a))+"/"+Integer.signum(s.compare(a,d))+"/"+s.compare(a,a);'+END
            yield U+'RenderableSorter', f'sort({CAM},{ARR})', make+f'RenderableSorter s=new {name}(); '+fill+change+'s.sort(cam,list); '+show+END


def batches():
    owner = D+'ModelBatch'
    ctx, prov, sort, text = U+'RenderContext', U+'ShaderProvider', U+'RenderableSorter', 'java.lang.String'
    make = START+CAMERA+CONTEXT+ITEMS+'var q=g.provider(true); var o=new DefaultRenderableSorter(); '
    texts = '"attribute vec3 a_position;\\nuniform mat4 u_worldTrans;","uniform float u_f;"'
    kinds = {'()': '', f'({ctx})': 'c', f'({prov})': 'q', f'({sort})': 'o', f'({ctx},{prov})': 'c,q', f'({ctx},{sort})': 'c,o', f'({prov},{sort})': 'q,o', f'({ctx},{prov},{sort})': 'c,q,o', f'({text},{text})': texts, f'({FILE},{FILE})': 'g.file("attribute vec3 a_position;"),g.file("uniform float u_f;")'}
    for ctor, args in kinds.items():
        yield owner, '<init>'+ctor, make+f'var m=new ModelBatch({args}); g.log+="="+m.ownsRenderContext()+(m.getRenderContext()==c)+(m.getShaderProvider()==q)+(m.getRenderableSorter()==o)+";"; m.begin(cam); m.render(one); m.end();'+END
    new = make+'var m=new ModelBatch(q); g.log=""; '
    both = make+'var m=new ModelBatch(c,q,o); g.log=""; '
    list_ = 'var list=new Array<ModelInstance>(); list.add(one); list.add(three); list.add(two); '
    own = 'var e=g.echo("own",true); var env=g.environment(); '
    for batch in (new, both):
        yield owner, f'begin({CAM})', batch+'m.begin(cam); g.log+=m.getCamera()==cam;'+safe('m.begin(cam);')+END
        yield owner, 'end()', batch+'m.begin(cam); m.render(one); m.end(); g.log+=(m.getCamera()==null)+";"; m.begin(cam); m.end();'+END
        yield owner, 'flush()', batch+'m.begin(cam); m.render(one); m.render(two); m.flush(); m.flush(); m.render(three); m.end();'+END
        yield owner, 'dispose()', batch+'m.begin(cam); m.render(one); m.end(); g.log=""; m.dispose();'+END
        yield owner, 'getCamera()', batch+'g.log+=(m.getCamera()==null); m.begin(cam); g.log+=(m.getCamera()==cam);'+END
        yield owner, f'setCamera({CAM})', batch+'var other=g.camera(); m.begin(cam); m.setCamera(other); m.render(one); m.setCamera(cam); g.log+=m.getCamera()==cam;'+END
        yield owner, f'setCamera({CAM})', batch+safe('m.setCamera(cam);')+END
        for method, body in (('getRenderContext()', 'm.getRenderContext()==c'), ('getShaderProvider()', 'm.getShaderProvider()==q'), ('getRenderableSorter()', 'm.getRenderableSorter()==o'), ('ownsRenderContext()', 'm.ownsRenderContext()')):
            yield owner, method, batch+f'g.log+={body};'+END
        yield owner, f'render({REN})', batch+'m.begin(cam); var r=one.getRenderable(new Renderable()); m.render(r); g.log+=r.shader!=null; m.end();'+END
        env, sh, src, it = D+'Environment', D+'Shader', D+'RenderableProvider', 'java.lang.Iterable'
        for kind, call in ((src, 'one'), (it, 'list')):
            for extra, args in (('', ''), (','+env, ',env'), (','+sh, ',e'), (','+env+','+sh, ',env,e')):
                yield owner, f'render({kind}{extra})', batch+list_+own+f'm.begin(cam); m.render({call}{args}); m.render(two{args}); m.end();'+END
    for name in ('DefaultShaderProvider', 'DepthShaderProvider'):
        yield owner, 'end()', make+f'var m=new ModelBatch(new {name}()); m.begin(cam); m.render(one,g.environment()); m.render(two,g.environment()); m.render(three,g.environment()); m.end();'+END
    collect = 'var list=new Array<Renderable>(); var pool=g.pool(); '
    show = 'g.log+=list.size; for (int i=0;i<list.size;i++) g.show(list.get(i));'
    yield D+'ModelInstance', f'getRenderables({ARR},{POOL})', make+collect+'g.log=""; one.getRenderables(list,pool); two.getRenderables(list,pool); '+show+END
    yield D+'ModelInstance', f'getRenderables({ARR},{POOL})', make+collect+'g.log=""; three.userData="mine"; three.nodes.get(0).parts.get(0).enabled=false; three.getRenderables(list,pool); g.log+=list.size;'+END
    yield D+'RenderableProvider', f'getRenderables({ARR},{POOL})', make+collect+'g.log=""; RenderableProvider s=one; s.getRenderables(list,pool); '+show+END
    part = START+CAMERA+BOX+'var p=new ShaderProgram("attribute vec3 a_position;","uniform float u_f;"); g.log=""; '
    yield D+'model.MeshPart', f'render({PROG})', part+'r.meshPart.render(p);'+END
    for auto in ('true', 'false'):
        yield D+'model.MeshPart', f'render({PROG},boolean)', part+f'r.meshPart.render(p,{auto});'+END


def caches():
    owner = D+'ModelCache'
    make = START+CAMERA+CONTEXT+ITEMS+'var list=new Array<Renderable>(); var pool=g.pool(); var h=new ModelCache(); g.log=""; '
    out = 'h.getRenderables(list,pool); g.log+="="+list.size; for (int i=0;i<list.size;i++) g.show(list.get(i));'
    adds = ('h.add(one);', 'h.add(one); h.add(two); h.add(three);', 'h.add(one); h.add(one.copy()); h.add(three);', '', 'var r=one.getRenderable(new Renderable()); r.meshPart.primitiveType=1; h.add(r); h.add(one);', 'var r=one.getRenderable(new Renderable()); r.bones=new Matrix4[]{new Matrix4()}; h.add(r); h.add(two);')
    for add in adds:
        yield owner, 'end()', make+'h.begin(); '+add+' h.end(); '+out+END
        yield owner, f'begin({CAM})', make+'h.begin(cam); '+add+' h.end(); list.clear(); h.begin(cam); h.add(two); h.end(); '+out+END
        yield owner, f'getRenderables({ARR},{POOL})', make+'h.begin(); '+add+' h.end(); '+out+' var m=new ModelBatch(g.provider(true)); m.begin(cam); m.render(h); m.end();'+END
        yield owner, 'dispose()', make+'h.begin(); '+add+' h.end(); g.log=""; h.dispose();'+END
    yield owner, '<init>()', make+'h.getRenderables(list,pool); g.log+=list.size;'+END
    yield owner, f'<init>({U}RenderableSorter,{D}ModelCache$MeshPool)', make+'h=new ModelCache(new Sorter(),new TightMeshPool()); h.begin(); h.add(one); h.add(three); h.end(); '+out+END
    many = 'var all=new Array<ModelInstance>(); all.add(one); all.add(three); '
    yield owner, f'add({D}RenderableProvider)', make+'h.begin(); h.add(three); h.end(); '+out+END
    yield owner, f'add({REN})', make+'h.begin(); h.add(two.getRenderable(new Renderable())); h.end(); '+out+END
    yield owner, 'add(java.lang.Iterable)', make+many+'h.begin(); h.add(all); h.end(); '+out+END
    for method, body in (('end()', 'h.end();'), ('begin()', 'h.begin(); h.begin();'), (f'add({REN})', 'h.add(two.getRenderable(new Renderable()));'), (f'getRenderables({ARR},{POOL})', 'h.begin(); h.getRenderables(list,pool);'), ('dispose()', 'h.begin(); h.dispose();')):
        yield owner, method, make+safe(body)+END
    layout = 'var l=new VertexAttributes(VertexAttribute.Position()); var k=new VertexAttributes(VertexAttribute.Position(),VertexAttribute.Normal()); '
    show = 'g.log+=a.getMaxVertices()+"/"+a.getMaxIndices()+"/"+a.getVertexSize();'
    for name in ('SimpleMeshPool', 'TightMeshPool'):
        for face, held in ((D+'ModelCache$'+name, 'var h='), (D+'ModelCache$MeshPool', 'MeshPool h=')):
            new = START+layout+held+f'new {name}(); '
            if held == 'var h=':
                yield face, '<init>()', new+'g.log+=h instanceof MeshPool;'+END
                yield face, 'dispose()', new+'var a=h.obtain(l,8,6); g.log=""; h.dispose(); h.dispose();'+END
            for size in ('8,6', '8,70000', '5000,0'):
                yield face, f'obtain({G}VertexAttributes,int,int)', new+f'var a=h.obtain(l,{size}); '+show+f' var b=h.obtain(l,{size}); g.log+=a==b;'+END
            yield face, 'flush()', new+'var a=h.obtain(l,8,6); var b=h.obtain(k,8,6); h.flush(); g.log+=(h.obtain(k,8,6)==b)+"/"+(h.obtain(l,8,6)==a)+"/"+(h.obtain(l,4,4)==a);'+END
    owner = U+'ShapeCache'
    for ctor, args in (('()', ''), (f'(int,int,{G}VertexAttributes,int)', '30,40,new VertexAttributes(VertexAttribute.Position()),4')):
        new = START+'var list=new Array<Renderable>(); '+f'var h=new ShapeCache({args}); g.log=""; '
        see = 'h.getRenderables(list,g.pool()); g.log+=list.size; g.show(list.get(0));'
        yield owner, '<init>'+ctor, new+see+END
        yield owner, 'begin()', new+'var b=h.begin(); b.line(0,0,0,1,2,3); h.end(); '+see+END
        yield owner, 'begin(int)', new+'var b=h.begin(4); b.triangle(new Vector3(0,0,0),new Vector3(1,0,0),new Vector3(0,1,0)); h.end(); '+see+END
        yield owner, 'end()', new+safe('h.begin(); h.begin();')+' h.end(); '+safe('h.end();')+see+END
        yield owner, 'dispose()', new+'h.begin(); h.end(); g.log=""; h.dispose();'+END
        yield owner, 'getMaterial()', new+'g.log+=h.getMaterial().size(); h.getMaterial().set(ColorAttribute.createDiffuse(1,0,0,1)); '+see+END
        yield owner, 'getWorldTransform()', new+'h.getWorldTransform().setToTranslation(1,2,3); '+see+END
        yield owner, f'getRenderables({ARR},{POOL})', new+see+END


def builders():
    owner = U+'ModelBuilder'
    start = START+MODEL+'var mat=g.material("plain"); g.log=""; '
    show = ' g.showModel(m);'
    shapes = {'Box': ('float,float,float', '1,2,3', ()), 'Rect': (','.join(['float']*15), '0,0,0,1,0,0,1,1,0,0,1,0,0,0,1', ()), 'Cylinder': ('float,float,float,int', '1,2,3,4', ('float,float', '10,200')),
              'Cone': ('float,float,float,int', '1,2,3,4', ('float,float', '10,200')), 'Sphere': ('float,float,float,int,int', '1,2,3,4,3', ('float,float,float,float', '10,200,20,120')), 'Capsule': ('float,float,int', '1,3,4', ())}
    for name, (types, args, angles) in shapes.items():
        for prim, value in (('', ''), (',int', ',4')) + ((('', ''), (',int', ',1')) if name in ('Box', 'Rect') else ()):
            for more, extra in (('', ''), angles and (','+angles[0], ','+angles[1])) if angles else (('', ''),):
                for usage in ('1', '9', '1|8|16'):
                    yield owner, f'create{name}({types}{prim},{MAT},long{more})', start+f'var m=mb.create{name}({args}{value},mat,{usage}{extra});'+show+END
    vec = 'com.badlogic.gdx.math.Vector3'
    for usage in ('1', '9'):
        yield owner, f'createArrow({vec},{vec},{MAT},long)', start+f'var m=mb.createArrow(new Vector3(0,0,0),new Vector3(1,2,3),mat,{usage});'+show+END
        yield owner, f'createArrow(float,float,float,float,float,float,float,float,int,int,{MAT},long)', start+f'var m=mb.createArrow(0,0,0,1,2,3,0.2f,0.3f,4,4,mat,{usage});'+show+END
        yield owner, f'createXYZCoordinates(float,{MAT},long)', start+f'var m=mb.createXYZCoordinates(2,mat,{usage}|4);'+show+END
        yield owner, f'createXYZCoordinates(float,float,float,int,int,{MAT},long)', start+f'var m=mb.createXYZCoordinates(2,0.2f,0.3f,4,4,mat,{usage});'+show+END
    for args in ('2,3,1,0.5f', '1,0,2,2', '3,3,0.1f,0.1f'):
        yield owner, f'createLineGrid(int,int,float,float,{MAT},long)', start+f'var m=mb.createLineGrid({args},mat,1);'+show+END
    yield owner, '<init>()', start+safe('mb.end();')+END
    for method, body in (('begin()', 'mb.begin(); mb.begin();'), ('end()', 'mb.begin(); mb.end(); mb.end();'), ('node()', 'mb.node();'), (f'manage(com.badlogic.gdx.utils.Disposable)', 'mb.manage(g.paint(1));')):
        yield owner, method, start+safe(body)+END
    yield owner, 'begin()', start+'mb.begin(); var m=mb.end();'+show+END
    parts = 'var a=mb.part("a",4,9,mat); a.box(1,1,1); var b=mb.part("b",1,9,g.material("other")); b.line(0,0,0,1,1,1); '
    yield owner, 'end()', start+'mb.begin(); '+parts+'var m=mb.end();'+show+END
    yield owner, 'node()', start+'mb.begin(); var n=mb.node(); n.translation.set(1,2,3); '+parts+'var o=mb.node(); g.log+=n.id+"/"+o.id; mb.part("c",4,1,mat).box(2,2,2); var m=mb.end();'+show+END
    yield owner, f'node(java.lang.String,{D}Model)', start+'var base=mb.createBox(1,1,1,mat,9); base.manageDisposable(g.paint(3)); mb.begin(); var n=mb.node("deep",base); g.log+=n.id+"/"+n.getChildCount(); var m=mb.end(); g.log="";'+show+' m.dispose();'+END
    yield owner, 'manage(com.badlogic.gdx.utils.Disposable)', start+'mb.begin(); mb.manage(g.paint(1)); var m=mb.end(); m.dispose();'+END
    yield owner, f'part(java.lang.String,int,long,{MAT})', start+'mb.begin(); '+parts+'g.log+=a==b; var m=mb.end();'+show+END
    yield owner, f'part(java.lang.String,int,{G}VertexAttributes,{MAT})', start+'mb.begin(); var l=new VertexAttributes(VertexAttribute.Position()); var a=mb.part("a",4,l,mat); a.triangle(new Vector3(0,0,0),new Vector3(1,0,0),new Vector3(0,1,0)); var b=mb.part("b",4,new VertexAttributes(VertexAttribute.Position()),mat); g.log+=a==b; var m=mb.end();'+show+END
    mesh = 'var o=mb.createBox(1,1,1,mat,9).meshes.get(0); g.log=""; mb.begin(); '
    yield owner, f'part(java.lang.String,{G}Mesh,int,{MAT})', start+mesh+'var a=mb.part("x",o,4,mat); g.log+=a.id+"/"+a.offset+"/"+a.size; var m=mb.end();'+show+END
    yield owner, f'part(java.lang.String,{G}Mesh,int,int,int,{MAT})', start+mesh+'var a=mb.part("x",o,4,6,12,mat); g.log+=a.id+"/"+a.offset+"/"+a.size; var m=mb.end();'+show+END
    yield owner, f'part({D}model.MeshPart,{MAT})', start+mesh+'mb.part(new MeshPart("y",o,3,9,1),mat); mb.part(new MeshPart("z",o,0,3,1),mat); var m=mb.end();'+show+END
    yield owner, f'rebuildReferences({D}Model)', start+'var m=mb.createBox(1,1,1,mat,9); m.materials.clear(); m.meshes.clear(); m.nodes.get(0).parts.get(0).material=g.material("glass"); ModelBuilder.rebuildReferences(m);'+show+END


def outlines():
    make = START+CAMERA+BOX+'var b=new MeshBuilder(); b.begin(new VertexAttributes(VertexAttribute.Position(),VertexAttribute.ColorUnpacked()),1); g.log=""; '
    done = ' g.showMesh(b.end());'
    colors = ['new Color(1,0,0,1)', 'new Color(0,1,0,1)', 'new Color(0,0,1,1)', 'new Color(1,1,0,1)', 'new Color(0,1,1,1)']
    color = G+'Color'
    for name in SHAPES+OLD_SHAPES:
        yield SH+name, '<init>()', START+f'g.log+=new {name}()!=null;'+END
    owner = SH+'FrustumShapeBuilder'
    yield owner, f'build({U}MeshPartBuilder,{CAM})', make+'FrustumShapeBuilder.build(b,cam);'+done+END
    yield owner, f'build({U}MeshPartBuilder,{CAM},{",".join([color]*5)})', make+f'FrustumShapeBuilder.build(b,cam,{",".join(colors)});'+done+END
    yield owner, f'build({U}MeshPartBuilder,com.badlogic.gdx.math.Frustum,{color},{color})', make+f'FrustumShapeBuilder.build(b,cam.frustum,{colors[0]},{colors[1]});'+done+END
    owner = SH+'RenderableShapeBuilder'
    three = ','.join(colors[:3])
    for source in ('inst', 'new ModelInstance(mb.createBox(1,2,1,mat,9|128|256),0,1,0)', 'new ModelInstance(mb.createSphere(1,2,1,4,3,mat,1),0,1,0)'):
        ready = make+'var mat=g.material("plain"); '+f'var src={source}; g.log=""; '
        yield owner, f'buildNormals({U}MeshPartBuilder,{D}RenderableProvider,float)', ready+'RenderableShapeBuilder.buildNormals(b,src,0.5f);'+done+END
        yield owner, f'buildNormals({U}MeshPartBuilder,{D}RenderableProvider,float,{",".join([color]*3)})', ready+f'RenderableShapeBuilder.buildNormals(b,src,0.5f,{three});'+done+END
        yield owner, f'buildNormals({U}MeshPartBuilder,{REN},float,{",".join([color]*3)})', ready+f'RenderableShapeBuilder.buildNormals(b,src.getRenderable(new Renderable()),2,{three});'+done+END


def fixtures():
    for group in (binders, contexts, base, setters, shader_kinds, providers, sorters, batches, caches, builders, outlines):
        yield from group()


INSTANCES = {
    'Shader': 'new DefaultShader(r)', 'BaseShader': 'new DefaultShader(r)', 'DefaultShader': 'new DefaultShader(r)', 'DepthShader': 'new DepthShader(r)', 'Setter': 'new Bones(1)', 'GlobalSetter': 'g.setter("x",true)', 'LocalSetter': 'new Bones(1)',
    'Setters': 'new Setters()', 'Bones': 'new Bones(1)', 'ACubemap': 'new ACubemap(1,1)', 'TextureBinder': 'new DefaultTextureBinder(0)', 'DefaultTextureBinder': 'new DefaultTextureBinder(0)', 'RenderContext': 'c', 'ShaderProvider': 'g.provider(true)',
    'BaseShaderProvider': 'new DepthShaderProvider()', 'DefaultShaderProvider': 'new DefaultShaderProvider()', 'DepthShaderProvider': 'new DepthShaderProvider()', 'RenderableSorter': 'new Sorter()', 'DefaultRenderableSorter': 'new DefaultRenderableSorter()',
    'ShapeCache': 'new ShapeCache()', 'ModelBuilder': 'mb', 'RenderableProvider': 'new ShapeCache()', 'ModelBatch': 'new ModelBatch()', 'ModelCache': 'new ModelCache()', 'MeshPool': 'new TightMeshPool()', 'Sorter': 'new Sorter()', 'SimpleMeshPool': 'new SimpleMeshPool()',
    'TightMeshPool': 'new TightMeshPool()', 'BaseShapeBuilder': 'new BoxShapeBuilder()', 'FrustumShapeBuilder': 'new FrustumShapeBuilder()', 'RenderableShapeBuilder': 'new RenderableShapeBuilder()'}


def type_checks():
    for name in EXPORTS:
        yield OWNERS[name], '@type', f'modelDraw{name}Type()'
    yield S+'DepthShader$Config', '@type', 'modelDrawDepthConfigType()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'modelDrawCase{i}()'


def ts(body):
    text = convert(body)
    text = re.sub(r'new Matrix4\[\]\{([^}]*)\}', r'[\1]', text)
    text = re.sub(r'for \(int i:new int\[\]\{([^}]*)\}\)', r'for (const i of [\1])', text)
    text = text.replace('.meshes.get(0);', '.meshes.get(0) as any;')
    text = re.sub(r'\bint (id|i)=', r'let \1=', text).replace('new Array<', 'new GdxArray<').replace('Integer.signum', 'Math.sign').replace('(Object)', '')
    text = re.sub(r'\b(TextureBinder|ShaderProvider|BaseShaderProvider|Shader|RenderableSorter|RenderableProvider|MeshPool) (b|q|s|h)=', r'const \2:\1=', text)
    text = re.sub(r'(\bg\.provider\(true\)|\bnew Setters\(\)|\bh|\bt) instanceof (\w+)', r'ClassReflection.isInstance(\2,\1)', text)
    text = text.replace('.length+', '.length+')
    return text


def helpers(language):
    java = language == 'java'
    start = START+CONTEXT+BOX
    rows = [(name, f'{value} instanceof {name}', f'ClassReflection.isInstance({name},{value})') for name, value in INSTANCES.items()]
    for name, one, two in rows:
        if java:
            yield f'static Object modelDraw{name}Type() {{ {start} Object v={one.split(" instanceof ")[0].replace("(Object)", "")}; Object w=mat4(); g.end(); boolean a=v instanceof {one.split(" instanceof ")[1]}, b=w instanceof {one.split(" instanceof ")[1]}; return a && !b; }}\n'
        else:
            yield f'function modelDraw{name}Type():any {{ {ts(start)} const v:unknown={two.split(",", 1)[1][:-1]}; const type:any={two.split("(")[1].split(",")[0]}; g.end(); return ClassReflection.isInstance(type,v) && !ClassReflection.isInstance(type,new Matrix4()); }}\n'
    yield ('static Object' if java else 'function') + ' modelDrawDepthConfigType() { var g=new ModelTrace(); return g.isDepth(g.depth()) && !g.isDepth(new Config()); }\n'
    if java:
        yield 'static Object mat4() { return new Matrix4(); }\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object modelDrawCase{i}() {{ {body} }}\n' if java else f'function modelDrawCase{i}():any {{ {ts(body)} }}\n'


JAVA = r'''package probes;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g3d.*;
import com.badlogic.gdx.graphics.g3d.attributes.*;
import com.badlogic.gdx.graphics.g3d.model.*;
import com.badlogic.gdx.graphics.g3d.shaders.*;
import com.badlogic.gdx.graphics.g3d.utils.*;
import com.badlogic.gdx.graphics.glutils.ShaderProgram;
import com.badlogic.gdx.math.*;
import com.badlogic.gdx.utils.*;
import java.nio.IntBuffer;
import java.util.ArrayList;
public final class ModelTrace extends GlTrace {
    private final ArrayList<String> types = new ArrayList<>();
    private boolean fail;
    private static int code(String word) {
        switch (word) {
        case "int": return 5124; case "ivec2": return 35667; case "ivec3": return 35668; case "ivec4": return 35669;
        case "sampler2D": return 35678; case "samplerCube": return 35680; case "mat3": return 35675; case "mat4": return 35676; default: return 5126;
        }
    }
    public String out() { return log.replace('\n', '|'); }
    /** Messages that the JVM writes itself differ between versions, so the kind stands for them. */
    public String fault(Exception e) { return e instanceof GdxRuntimeException || e instanceof IllegalArgumentException ? "" + e.getMessage() : e.getClass().getSimpleName(); }
    @Override protected String text(Object value) {
        if (value instanceof String && ((String)value).length() > 60) { String s = (String)value; long sum = 0; for (int i = 0; i < s.length(); i++) sum = (sum * 31 + s.charAt(i)) % 1000003; return s.length() + "#" + sum; }
        return super.text(value);
    }
    @Override protected void names(String text, String word, ArrayList<String> list) {
        for (String row : text.split("\n")) {
            String line = row.trim();
            if (!line.startsWith(word)) continue;
            line = line.substring(0, line.indexOf(';'));
            String name = line.substring(line.lastIndexOf(' ') + 1), type = line.substring(word.length()).trim().split(" ")[0];
            if (name.contains("[")) name = name.substring(0, name.indexOf('['));
            if (list.contains(name)) continue;
            list.add(name); if (word.equals("uniform")) types.add(type);
        }
    }
    @Override protected Object call(String name, Object[] a) {
        if (name.equals("glCreateProgram")) { attributes.clear(); uniforms.clear(); types.clear(); }
        if (name.equals("glShaderSource") && attributes.size() > 0 && ((String)a[1]).contains("attribute ")) { attributes.clear(); uniforms.clear(); types.clear(); }
        Object result = super.call(name, a);
        if (name.equals("glGetIntegerv")) for (int i = 0; i < 16; i++) ((IntBuffer)a[1]).put(i, 16);
        if (name.equals("glGetProgramiv") && fail && (Integer)a[1] == 35714) ((IntBuffer)a[2]).put(0, 0);
        if (name.equals("glGetActiveUniform")) ((IntBuffer)a[3]).put(0, code(types.get((Integer)a[1])));
        if (name.equals("glGetUniformLocation")) {
            String key = (String)a[1];
            if (key.contains("[") && uniforms.contains(key.substring(0, key.indexOf('[')))) { if (!uniforms.contains(key)) { uniforms.add(key); types.add("float"); } return uniforms.indexOf(key); }
        }
        return result;
    }
    private final class Paint extends GLTexture {
        private final int id;
        Paint(int id) { super(3553, 0); this.id = id; }
        @Override public int getWidth() { return 1; } @Override public int getHeight() { return 1; } @Override public int getDepth() { return 0; }
        @Override public boolean isManaged() { return false; } @Override protected void reload() {}
        @Override public void bind(int unit) { log += "bind" + id + "@" + unit + ";"; }
        @Override public void unsafeSetWrap(Texture.TextureWrap u, Texture.TextureWrap v) { log += "wrap" + u + "/" + v + ";"; }
        @Override public void unsafeSetFilter(Texture.TextureFilter u, Texture.TextureFilter v) { log += "filter" + u + "/" + v + ";"; }
        @Override public void dispose() { log += "free" + id + ";"; }
    }
    private final GLTexture[] paints = {new Paint(0), new Paint(1), new Paint(2), new Paint(3)};
    public GLTexture paint(int id) { return paints[id]; }
    @SuppressWarnings({"unchecked", "rawtypes"}) public TextureDescriptor<Texture> texture(int id) {
        return new TextureDescriptor(paints[id], id == 0 ? null : Texture.TextureFilter.Linear, Texture.TextureFilter.Nearest, Texture.TextureWrap.Repeat, id == 2 ? null : Texture.TextureWrap.ClampToEdge);
    }
    @SuppressWarnings({"unchecked", "rawtypes"}) private CubemapAttribute cubemap() { return new CubemapAttribute(CubemapAttribute.EnvironmentMap, (TextureDescriptor)texture(1)); }
    public Camera camera() { PerspectiveCamera out = new PerspectiveCamera(60, 100, 50); out.position.set(1, 2, 8); out.near = 1; out.far = 20; out.update(); return out; }
    public Material material(String kind) {
        Material out = new Material(kind);
        if (kind.equals("plain")) out.set(ColorAttribute.createDiffuse(1, 0.5f, 0.25f, 1));
        if (kind.equals("glass")) out.set(new BlendingAttribute(true, 770, 771, 0.5f));
        if (kind.equals("other")) out.set(ColorAttribute.createDiffuse(0, 0.5f, 1, 1));
        if (kind.equals("rich")) {
            long[] colors = {ColorAttribute.Diffuse, ColorAttribute.Specular, ColorAttribute.Emissive, ColorAttribute.Reflection};
            for (int i = 0; i < 4; i++) out.set(new ColorAttribute(colors[i], i * 0.25f, 0.5f, 1, 1));
            long[] maps = {TextureAttribute.Diffuse, TextureAttribute.Specular, TextureAttribute.Emissive, TextureAttribute.Reflection, TextureAttribute.Normal, TextureAttribute.Ambient};
            for (int i = 0; i < 6; i++) out.set(new TextureAttribute(maps[i], texture(i % 4), 0.25f * i, 0.5f, 2, 3, 0));
            out.set(FloatAttribute.createShininess(12)); out.set(FloatAttribute.createAlphaTest(0.75f)); out.set(IntAttribute.createCullFace(1028)); out.set(new DepthTestAttribute(513, 0.25f, 0.75f, false)); out.set(cubemap());
            out.set(new BlendingAttribute(true, 1, 0, 0.25f));
        }
        return out;
    }
    public Environment environment() {
        Environment out = new Environment();
        out.set(new ColorAttribute(ColorAttribute.AmbientLight, 0.25f, 0.5f, 0.75f, 1)); out.set(new ColorAttribute(ColorAttribute.Fog, 1, 0, 0.5f, 1));
        out.add(new com.badlogic.gdx.graphics.g3d.environment.DirectionalLight().set(1, 0.5f, 0, 0, -1, 0)); out.add(new com.badlogic.gdx.graphics.g3d.environment.DirectionalLight().set(0, 0.5f, 1, 1, 0, 0));
        out.add(new com.badlogic.gdx.graphics.g3d.environment.PointLight().set(0.5f, 0.5f, 1, 1, 2, 3, 10)); out.add(new com.badlogic.gdx.graphics.g3d.environment.SpotLight().set(1, 1, 1, 0, 5, 0, 0, -1, 0, 5, 30, 2));
        return out;
    }
    public Attributes all(Renderable from) { Attributes out = new Attributes(); if (from.environment != null) out.set(from.environment); if (from.material != null) out.set(from.material); return out; }
    public DepthShader.Config depth() { return new DepthShader.Config(); }
    public DepthShader.Config depth(String vertex, String fragment) { return new DepthShader.Config(vertex, fragment); }
    public boolean isDepth(Object value) { return value instanceof DepthShader.Config; }
    public Matrix4 view(Camera camera) { return new Matrix4(camera.view); }
    public Matrix3 turn(Camera camera) { return new Matrix3().set(camera.view); }
    public ShaderProgram broken() { fail = true; ShaderProgram out = new ShaderProgram("attribute vec3 a_position;", "void main;"); fail = false; return out; }
    public BaseShader base() {
        return new BaseShader() {
            @Override public void init() { log += "init;"; } @Override public int compareTo(Shader other) { return 0; } @Override public boolean canRender(Renderable item) { return true; }
        };
    }
    public BaseShader.Validator validator(String name, boolean valid) { return (shader, id, item) -> { log += name + id + (item == null) + ";"; return valid; }; }
    private void note(String name, int id, Renderable item, Attributes held) { log += name + id + (item == null) + (held == null ? "-" : "" + held.size()) + ";"; }
    public BaseShader.Setter setter(String name, boolean global) {
        if (global) return new BaseShader.GlobalSetter() { @Override public void set(BaseShader shader, int id, Renderable item, Attributes held) { note(name, id, item, held); } };
        return new BaseShader.LocalSetter() { @Override public void set(BaseShader shader, int id, Renderable item, Attributes held) { note(name, id, item, held); } };
    }
    public Shader echo(String name, boolean able) {
        return new Shader() {
            @Override public void init() { log += name + "init;"; } @Override public int compareTo(Shader other) { return 4; } @Override public boolean canRender(Renderable item) { log += name + "can;"; return able; }
            @Override public void begin(Camera camera, RenderContext context) { log += name + "begin" + n(camera.position.z) + ";"; } @Override public void end() { log += name + "end;"; } @Override public void dispose() { log += name + "free;"; }
            @Override public void render(Renderable item) { log += name + "render"; show(item); }
        };
    }
    public BaseShaderProvider provider(boolean able) { return new BaseShaderProvider() { @Override protected Shader createShader(Renderable item) { log += "make;"; return echo("s", able); } }; }
    public FileHandle file(String text) { return new FileHandle("none") { @Override public String readString() { return text; } }; }
    public Pool<Renderable> pool() { return new Pool<Renderable>() { @Override protected Renderable newObject() { return new Renderable(); } }; }
    public void show(Renderable item) {
        MeshPart p = item.meshPart; Vector3 at = item.worldTransform.getTranslation(new Vector3());
        log += "{" + p.id + "," + p.offset + "," + p.size + "," + p.primitiveType + "," + n(p.radius) + "," + (item.material == null ? "-" : item.material.id) + "," + (item.environment != null) + "," + (item.shader != null) + "," + item.userData + "," + n(at.x) + "," + n(at.y) + "," + n(at.z) + "}";
        if (p.mesh != null) showMesh(p.mesh);
    }
    public void showMesh(Mesh mesh) {
        float[] v = new float[mesh.getNumVertices() * mesh.getVertexSize() / 4]; short[] o = new short[mesh.getNumIndices()];
        if (v.length > 0) mesh.getVertices(v); if (o.length > 0) mesh.getIndices(o);
        double sum = 0; for (int i = 0; i < v.length; i++) if (Math.abs(v[i]) < 1e14) sum += v[i] * (i % 7 + 1);
        log += "<" + mesh.getVertexSize() + "," + mesh.getNumVertices() + "," + mesh.getNumIndices() + "," + mesh.getMaxVertices() + "," + mesh.getMaxIndices() + "," + Math.round(sum * 100) + ":";
        for (int i = 0; i < Math.min(o.length, 60); i++) log += o[i] + " ";
        for (int i = 0; i < Math.min(v.length, 60); i++) log += n(v[i]) + " ";
        log += ">";
    }
    private void showNode(Node node) {
        log += "[" + node.id + "," + n(node.translation.x);
        for (int i = 0; i < node.parts.size; i++) { NodePart p = node.parts.get(i); log += ";" + p.meshPart.id + "," + p.meshPart.offset + "," + p.meshPart.size + "," + p.meshPart.primitiveType + "," + p.material.id; }
        for (int i = 0; i < node.getChildCount(); i++) showNode(node.getChild(i));
        log += "]";
    }
    public void showModel(Model model) {
        for (int i = 0; i < model.nodes.size; i++) showNode(model.nodes.get(i));
        log += model.materials.size + "/" + model.meshes.size + "/" + model.meshParts.size + "/";
        int held = 0; for (Disposable item : model.getManagedDisposables()) held++;
        log += held;
        for (int i = 0; i < model.meshes.size; i++) showMesh(model.meshes.get(i));
    }
}
'''

TS = r'''
const CODES:any={int:5124,ivec2:35667,ivec3:35668,ivec4:35669,sampler2D:35678,samplerCube:35680,mat3:35675,mat4:35676};
class Paint {
    glTarget=3553; trace:any; id:number;
    constructor(trace:any,id:number) { this.trace=trace; this.id=id; }
    bind(unit?:number):void { this.trace.log+="bind"+this.id+"@"+unit+";"; }
    unsafeSetWrap(u:any,v:any):void { this.trace.log+="wrap"+u+"/"+v+";"; }
    unsafeSetFilter(u:any,v:any):void { this.trace.log+="filter"+u+"/"+v+";"; }
    dispose():void { this.trace.log+="free"+this.id+";"; }
}
export class ModelTrace extends GlTrace {
    types:string[]=[]; fail=false;
    paints:any[]=[new Paint(this,0),new Paint(this,1),new Paint(this,2),new Paint(this,3)];
    out():string { return this.log.split("\n").join("|"); }
    fault(e:any):string { return e.name==="GdxRuntimeException" || e.name==="IllegalArgumentException" ? ""+e.message : ""+e.name; }
    text(value:any):string {
        if(typeof value==="string" && value.length>60) { let sum=0; for(let i=0;i<value.length;i++) sum=(sum*31+value.charCodeAt(i))%1000003; return value.length+"#"+sum; }
        return super.text(value);
    }
    names(text:string,word:string,list:string[]):void {
        for(const row of text.split("\n")) {
            let line=row.trim();
            if(!line.startsWith(word)) continue;
            line=line.substring(0,line.indexOf(";"));
            let name=line.substring(line.lastIndexOf(" ")+1); const type=line.substring(word.length).trim().split(" ")[0];
            if(name.includes("[")) name=name.substring(0,name.indexOf("["));
            if(list.includes(name)) continue;
            list.push(name); if(word==="uniform") this.types.push(type);
        }
    }
    forget():void { this.attributes=[]; this.uniforms=[]; this.types=[]; }
    call(name:string,a:any[]):any {
        if(name==="glCreateProgram" || (name==="glShaderSource" && this.attributes.length>0 && a[1].includes("attribute "))) this.forget();
        const result=super.call(name,a);
        if(name==="glGetIntegerv") for(let i=0;i<16;i++) a[1].put(i,16);
        if(name==="glGetProgramiv" && this.fail && a[1]===35714) a[2].put(0,0);
        if(name==="glGetActiveUniform") a[3].put(0,CODES[this.types[a[1]]]??5126);
        if(name==="glGetUniformLocation") {
            const key:string=a[1];
            if(key.includes("[") && this.uniforms.includes(key.substring(0,key.indexOf("[")))) { if(!this.uniforms.includes(key)) { this.uniforms.push(key); this.types.push("float"); } return this.uniforms.indexOf(key); }
        }
        return result;
    }
    paint(id:number):any { return this.paints[id]; }
    texture(id:number):TextureDescriptor { return new TextureDescriptor(this.paints[id],id===0 ? null : TextureFilter.Linear,TextureFilter.Nearest,TextureWrap.Repeat,id===2 ? null : TextureWrap.ClampToEdge); }
    camera():PerspectiveCamera { const out=new PerspectiveCamera(60,100,50); out.position.set(1,2,8); out.near=1; out.far=20; out.update(); return out; }
    material(kind:string):Material {
        const out=new Material(kind);
        if(kind==="plain") out.set(ColorAttribute.createDiffuse(1,0.5,0.25,1));
        if(kind==="glass") out.set(new BlendingAttribute(true,770,771,0.5));
        if(kind==="other") out.set(ColorAttribute.createDiffuse(0,0.5,1,1));
        if(kind==="rich") {
            const colors=[ColorAttribute.Diffuse,ColorAttribute.Specular,ColorAttribute.Emissive,ColorAttribute.Reflection];
            for(let i=0;i<4;i++) out.set(new ColorAttribute(colors[i],i*0.25,0.5,1,1));
            const maps=[TextureAttribute.Diffuse,TextureAttribute.Specular,TextureAttribute.Emissive,TextureAttribute.Reflection,TextureAttribute.Normal,TextureAttribute.Ambient];
            for(let i=0;i<6;i++) out.set(new TextureAttribute(maps[i],this.texture(i%4),0.25*i,0.5,2,3,0));
            out.set(FloatAttribute.createShininess(12)); out.set(FloatAttribute.createAlphaTest(0.75)); out.set(IntAttribute.createCullFace(1028)); out.set(new DepthTestAttribute(513,0.25,0.75,false)); out.set(new CubemapAttribute(CubemapAttribute.EnvironmentMap,this.texture(1)));
            out.set(new BlendingAttribute(true,1,0,0.25));
        }
        return out;
    }
    environment():Environment {
        const out=new Environment();
        out.set(new ColorAttribute(ColorAttribute.AmbientLight,0.25,0.5,0.75,1)); out.set(new ColorAttribute(ColorAttribute.Fog,1,0,0.5,1));
        out.add(new DirectionalLight().set(1,0.5,0,0,-1,0)); out.add(new DirectionalLight().set(0,0.5,1,1,0,0));
        out.add(new PointLight().set(0.5,0.5,1,1,2,3,10)); out.add(new SpotLight().set(1,1,1,0,5,0,0,-1,0,5,30,2));
        return out;
    }
    all(from:Renderable):Attributes { const out=new Attributes(); if(from.environment) out.set(from.environment as any); if(from.material) out.set(from.material as any); return out; }
    depth(vertex?:string,fragment?:string):DepthConfig { return vertex===undefined ? new DepthConfig() : new DepthConfig(vertex,fragment as string); }
    isDepth(value:any):boolean { return ClassReflection.isInstance(DepthConfig,value); }
    view(camera:any):any { return new Matrix4(camera.view); }
    turn(camera:any):any { return new Matrix3().set(camera.view); }
    broken():ShaderProgram { this.fail=true; const out=new ShaderProgram("attribute vec3 a_position;","void main;"); this.fail=false; return out; }
    base():BaseShader { const out=new BaseShader(); const start=out.init; out.init=((program?:ShaderProgram,item?:Renderable)=>{ if(program) start(program,item??null); else this.log+="init;"; }) as any; out.compareTo=()=>0; out.canRender=()=>true; return out; }
    validator(name:string,valid:boolean):Validator { return {validate:(shader:any,id:number,item:any)=>{ this.log+=name+id+(item===null)+";"; return valid; }} as any; }
    setter(name:string,global:boolean):Setter {
        const out=global ? new GlobalSetter() : new LocalSetter();
        out.set=(shader:any,id:number,item:any,held:any)=>{ this.log+=name+id+(item===null)+(held===null ? "-" : ""+held.size())+";"; };
        return out;
    }
    echo(name:string,able:boolean):Shader {
        return {init:()=>{ this.log+=name+"init;"; },compareTo:()=>4,canRender:()=>{ this.log+=name+"can;"; return able; },begin:(camera:any)=>{ this.log+=name+"begin"+this.n(camera.position.z)+";"; },
            end:()=>{ this.log+=name+"end;"; },dispose:()=>{ this.log+=name+"free;"; },render:(item:any)=>{ this.log+=name+"render"; this.show(item); }};
    }
    provider(able:boolean):BaseShaderProvider { const out=new BaseShaderProvider(); out.createShader=()=>{ this.log+="make;"; return this.echo("s",able); }; return out; }
    file(text:string):any { return {readString:()=>text}; }
    pool():any { const out:any=new FlushablePool<any>(); out.newObject=()=>new Renderable(); return out; }
    show(item:any):void {
        if(!item?.meshPart) { super.show(item); return; }
        const p=item.meshPart, at=item.worldTransform.getTranslation(new Vector3());
        this.log+="{"+p.id+","+p.offset+","+p.size+","+p.primitiveType+","+this.n(p.radius)+","+(item.material===null ? "-" : item.material.id)+","+(item.environment!==null)+","+(item.shader!==null)+","+item.userData+","+this.n(at.x)+","+this.n(at.y)+","+this.n(at.z)+"}";
        if(p.mesh!==null) this.showMesh(p.mesh);
    }
    showMesh(mesh:any):void {
        const v:number[]=new Array(mesh.getNumVertices()*mesh.getVertexSize()/4).fill(0), o:number[]=new Array(mesh.getNumIndices()).fill(0);
        if(v.length>0) mesh.getVertices(v);
        if(o.length>0) mesh.getIndices(o);
        let sum=0; for(let i=0;i<v.length;i++) if(Math.abs(v[i])<1e14) sum+=v[i]*(i%7+1);
        this.log+="<"+mesh.getVertexSize()+","+mesh.getNumVertices()+","+mesh.getNumIndices()+","+mesh.getMaxVertices()+","+mesh.getMaxIndices()+","+Math.round(sum*100)+":";
        for(let i=0;i<Math.min(o.length,60);i++) this.log+=o[i]+" ";
        for(let i=0;i<Math.min(v.length,60);i++) this.log+=this.n(v[i])+" ";
        this.log+=">";
    }
    showNode(node:any):void {
        this.log+="["+node.id+","+this.n(node.translation.x);
        for(let i=0;i<node.parts.size;i++) { const p=node.parts.get(i); this.log+=";"+p.meshPart.id+","+p.meshPart.offset+","+p.meshPart.size+","+p.meshPart.primitiveType+","+p.material.id; }
        for(let i=0;i<node.getChildCount();i++) this.showNode(node.getChild(i));
        this.log+="]";
    }
    showModel(model:any):void {
        for(let i=0;i<model.nodes.size;i++) this.showNode(model.nodes.get(i));
        this.log+=model.materials.size+"/"+model.meshes.size+"/"+model.meshParts.size+"/";
        let held=0; const items=model.getManagedDisposables(); const walk=items.iterator(); while(walk.hasNext()) { walk.next(); held++; }
        this.log+=held;
        for(let i=0;i<model.meshes.size;i++) this.showMesh(model.meshes.get(i));
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture/ModelTrace.java').write_text(JAVA)
    M = f'"{ROOT}/modules/gdx/'
    records = 'Attributes, Material, Environment, Renderable, TextureDescriptor, ColorAttribute, BlendingAttribute, TextureAttribute, FloatAttribute, IntAttribute, DepthTestAttribute, CubemapAttribute, type Validator'
    head = f'''import {{TextureFilter, TextureWrap, ClassReflection}} from {M}contracts.c";
import {{FlushablePool}} from {M}collections.c";
import {{Matrix3, Matrix4}} from {M}math.c";
import {{PerspectiveCamera, Vector3, DirectionalLight, PointLight, SpotLight}} from {M}vector3.c";
import {{{records}}} from {M}records.c";
import {{BaseShader, BaseShaderProvider, GlobalSetter, LocalSetter, Config as DepthConfig, type Setter, type Shader}} from {M}rendering.c";
'''
    trace = directory/'gl-trace.ts'
    trace.write_text(head + trace.read_text() + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ModelTrace gl-trace.ts\n')
    java = 'import probes.ModelTrace;\n' + ''.join(f'import {OWNERS[n].replace("$", ".")};\n' for n in EXPORTS)
    return java, f'import {{ModelTrace}} from "./gl-trace.ts";\nimport {{{", ".join(EXPORTS)}}} from {M}rendering.c";\n'
