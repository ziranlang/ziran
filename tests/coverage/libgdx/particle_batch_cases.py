"""The shader and the batches that draw 3D particles, and what a saved effect stores, on the JVM and ZX.
ParticleTrace writes down the graphics calls, the vertices of each batch and the state of a shader."""
from pathlib import Path

from loaded_cases import IMAGE
from manager_cases import BEGIN as ASSET_BEGIN, END
from manager_cases import ts as convert
from pixmap_cases import safe
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
P = 'com.badlogic.gdx.graphics.g3d.particles.'
G = 'com.badlogic.gdx.graphics.'
SHADER, SAVED = P+'ParticleShader', P+'ResourceData'
CONFIG, INPUTS, SETTERS, ALIGN, KIND = (f'{SHADER}${n}' for n in ('Config', 'Inputs', 'Setters', 'AlignMode', 'ParticleType'))
BUFFERED, BILL, POINT = (P+f'batches.{n}ParticleBatch' for n in ('Buffered', 'Billboard', 'PointSprite'))
REN, POOL, ARR, TEXTURE = G+'g3d.Renderable', 'com.badlogic.gdx.utils.Pool', 'com.badlogic.gdx.utils.Array', G+'Texture'
BLEND, DEPTH = (G+f'g3d.attributes.{n}Attribute' for n in ('Blending', 'DepthTest'))
MANAGER = 'com.badlogic.gdx.assets.AssetManager'
TYPES = (SHADER, CONFIG, INPUTS, SETTERS, BUFFERED, BILL, POINT, BILL+'$Config', SAVED, SAVED+'$SaveData', SAVED+'$AssetData', SAVED+'$Configurable')
BEGIN = ASSET_BEGIN.replace('AssetTrace', 'ParticleTrace')
OWN = {'Screen': 'AlignMode.Screen', 'ViewPoint': 'AlignMode.ViewPoint'}


def shaders():
    owner = SHADER
    for name in ('getDefaultVertexShader', 'getDefaultFragmentShader'):
        yield owner, name+'()', BEGIN+f'g.log+=ParticleShader.{name}();'+END
    for kind in ('Desktop', 'WebGL'):
        for i in range(8):
            yield owner, f'createPrefix({REN},{CONFIG})', BEGIN+f'g.kind="{kind}"; g.log+=ParticleShader.createPrefix(null,g.config({i}));'+END
    make = BEGIN+'var r=g.spot(false); g.log=""; '
    for form, types in enumerate((REN, f'{REN},{CONFIG}', f'{REN},{CONFIG},java.lang.String', f'{REN},{CONFIG},java.lang.String,java.lang.String,java.lang.String', f'{REN},{CONFIG},{G}glutils.ShaderProgram')):
        yield owner, f'<init>({types})', make+f'g.about(g.shade({form},r)); r.material=null; '+safe(f'g.shade({form},r);')+END
    for i in range(8):
        yield owner, f'<init>({REN},{CONFIG})', make+safe(f'g.about(g.shade(r,g.config({i})));')+END
    for plain in ('false', 'true'):
        yield owner, f'<init>({REN},{CONFIG})', make+f'var c=g.config(0); c.ignoreUnimplemented={plain}; r.material.set(ColorAttribute.createDiffuse(1,0,0,1)); '+safe('g.about(g.shade(r,c));')+END
    ready = make+'var s=g.shade(0,r); '
    yield owner, 'init()', ready+'s.init(); g.about(s); '+safe('s.init();')+END
    yield owner, 'begin('+G+'Camera,'+G+'g3d.utils.RenderContext)', ready+'s.init(); s.begin(g.eye(),g.context()); s.end();'+END
    for i in range(8):
        draw = make+f'var c=g.config({i}); var s=g.shade(r,c); s.init(); '
        yield owner, f'render({REN})', draw+'var x=g.context(); x.begin(); s.begin(g.eye(),x); s.render(r); s.render(r); s.end(); x.end();'+END
        yield owner, f'render({REN})', draw+f'c.defaultCullFace=1028; c.defaultDepthFunc=513; c.ignoreUnimplemented={"true" if i%2 else "false"}; r.material=g.stuff("glass"); r.material.set(TextureAttribute.createDiffuse(g.paper())); r.material.set(new DepthTestAttribute(516,0.25f,0.5f,true)); var x=g.context(); x.begin(); s.begin(g.eye(),x); '+safe('s.render(r);')+' r.material=g.stuff("plain"); r.material.set(TextureAttribute.createDiffuse(g.paper())); '+safe('s.render(r);')+' s.end(); x.end();'+END
    yield owner, 'end()', ready+'s.init(); var x=g.context(); x.begin(); s.begin(g.eye(),x); s.render(r); s.end(); s.begin(g.eye(),x); s.render(r); s.end(); s.end();'+END
    yield owner, 'dispose()', ready+'s.init(); s.dispose(); '+safe('s.dispose();')+END
    yield owner, f'canRender({REN})', ready+'g.log+=s.canRender(r); r.material.set(IntAttribute.createCullFace(0)); g.log+=s.canRender(r); r.material.set(ColorAttribute.createDiffuse(1,1,1,1)); g.log+=s.canRender(r)+","; var o=g.spot(true); g.log+=s.canRender(o);'+END
    yield owner, f'compareTo({G}g3d.Shader)', ready+'g.log+=s.compareTo(null)+","+s.compareTo(s)+","+s.compareTo(g.shade(0,r));'+END
    yield owner, 'equals(java.lang.Object)', ready+'g.log+=s.equals("x")+","+s.equals(s)+","+s.equals(null)+","+g.same(s,g.shade(0,r));'+END
    yield owner, f'equals({SHADER})', ready+'g.log+=s.equals(g.shade(0,r))+","+s.equals(s);'+END
    for name, field, value in (('CullFace', 'defaultCullFace', 1032), ('DepthFunc', 'defaultDepthFunc', 519)):
        yield owner, f'getDefault{name}()', ready+f'g.log+=s.getDefault{name}(); var c=g.config(0); c.{field}=5; s=g.shade(r,c); g.log+=","+s.getDefault{name}();'+END
        yield owner, f'setDefault{name}(int)', ready+f's.setDefault{name}({value}); g.log+=s.getDefault{name}(); s.setDefault{name}(-1); g.log+=","+s.getDefault{name}();'+END


def settings():
    forms = ('', ALIGN, f'{ALIGN},{KIND}', KIND, 'java.lang.String,java.lang.String')
    for i in range(8):
        yield CONFIG, f'<init>({forms[(0, 1, 1, 2, 2, 3, 3, 4)[i]]})', BEGIN+f'g.tell(g.config({i}));'+END
    for field, value in (('align', 'AlignMode.ViewPoint'), ('type', 'ParticleType.Point'), ('defaultCullFace', '7'), ('defaultDepthFunc', '8'), ('ignoreUnimplemented', 'false'), ('vertexShader', '"v"'), ('fragmentShader', '"f"')):
        yield CONFIG, field, BEGIN+f'var c=g.config(0); c.{field}={value}; g.tell(c);'+END
    for name in ('cameraInvDirection', 'cameraRight', 'regionSize', 'screenWidth'):
        yield INPUTS, name, f'return new ParticleTrace().entry("{name}");'
    for name in ('cameraRight', 'cameraUp', 'cameraInvDirection', 'cameraPosition', 'screenWidth', 'worldViewTrans'):
        yield SETTERS, name, BEGIN+f'g.sets("{name}");'+END
    yield INPUTS, '<init>()', 'return new ParticleTrace().holder(0);'
    yield SETTERS, '<init>()', 'return new ParticleTrace().holder(1);'


def buffered():
    make = BEGIN+'var b=g.own(); var d=g.cloud(3,0); '
    yield BUFFERED, 'begin()', make+'b.begin(); b.draw(d); g.log+=b.getBufferedCount()+","; b.begin(); g.log+=b.getBufferedCount();'+END
    yield BUFFERED, f'draw({P}renderers.ParticleControllerRenderData)', make+'b.draw(d); b.draw(g.cloud(0,0)); b.draw(g.cloud(2,1)); g.log+=b.getBufferedCount(); '+safe('b.draw(null);')+END
    yield BUFFERED, 'end()', make+'b.setCamera(g.eye()); b.begin(); b.end(); g.log+="empty;"; b.draw(d); b.draw(g.cloud(2,1)); b.end(); b.begin(); b.draw(d); b.end();'+END
    yield BUFFERED, 'ensureCapacity(int)', make+'b.ensureCapacity(4); b.ensureCapacity(2); b.ensureCapacity(5); b.ensureCapacity(0);'+END
    yield BUFFERED, 'resetCapacity()', make+'b.ensureCapacity(4); b.draw(d); b.resetCapacity(); g.log+=b.getBufferedCount(); b.ensureCapacity(2);'+END
    yield BUFFERED, 'getBufferedCount()', make+'g.log+=b.getBufferedCount(); b.draw(d); b.draw(d); g.log+=b.getBufferedCount();'+END
    yield BUFFERED, 'getSorter()', make+'g.log+=(b.getSorter()!=null)+","+(b.getSorter()==b.getSorter());'+END
    yield BUFFERED, f'setSorter({P}ParticleSorter)', make+'b.ensureCapacity(3); var s=g.sorter(); b.setSorter(s); g.log+=b.getSorter()==s; b.setCamera(g.eye()); b.ensureCapacity(6); b.draw(d); b.end(); '+safe('b.setSorter(null);')+END
    yield BUFFERED, f'setCamera({G}Camera)', make+'b.setSorter(g.sorter()); b.setCamera(g.eye()); b.setCamera(null);'+END


def batches():
    for owner, name, cloud in ((BILL, 'BillboardParticleBatch', 'cloud'), (POINT, 'PointSpriteParticleBatch', 'dots')):
        new = f'var b=new {name}(2); b.setTexture(g.paper()); b.setCamera(g.eye()); g.log=""; '
        make = BEGIN+new+f'var d=g.{cloud}(3,0); '
        draw = f'b.begin(); b.draw(d); b.draw(g.{cloud}(2,1)); b.end(); g.shown(b);'
        yield owner, '<init>(int)', BEGIN+f'var b=new {name}(3); g.shown(b); '+f'b.setCamera(g.eye()); b.draw(g.{cloud}(2,0)); b.end(); g.shown(b);'+END
        yield owner, '<init>()', BEGIN+f'var b=new {name}(); g.log+=b.getBufferedCount(); g.state(b.getBlendingAttribute());'+END
        yield owner, 'getBlendingAttribute()', make+'g.state(b.getBlendingAttribute()); b.getBlendingAttribute().opacity=0.5f; '+draw+END
        yield owner, f'getRenderables({ARR},{POOL})', make+'g.shown(b); '+draw+' b.begin(); g.shown(b); b.end();'+END
        yield owner, f'getRenderables({ARR},{POOL})', make+'b.setSorter(g.flat()); '+draw+END
        yield owner, f'setTexture({TEXTURE})', make+'b.setTexture(null); g.log+=b.getTexture()==null; var t=g.paper(); b.setTexture(t); g.log+=b.getTexture()==t; '+draw+' b.setTexture(g.paper()); '+draw+END
        yield owner, 'getTexture()', BEGIN+f'var b=new {name}(1); g.log+=b.getTexture()==null; var t=g.paper(); b.setTexture(t); g.log+=b.getTexture()==t;'+END
        files = BEGIN+IMAGE+'var m=g.manager(true); m.load("a.png",Texture.class); m.finishLoading(); var t=m.get("a.png",Texture.class); var r=new ResourceData<Object>(); '
        kept = files+f'var b=new {name}(2); b.setTexture(t); b.save(m,r); '
        yield owner, f'save({MANAGER},{SAVED})', kept+'g.kept(r); '+safe('b.save(m,r);')+END
        yield owner, f'load({MANAGER},{SAVED})', kept+f'var o=new {name}(1); o.load(m,r); g.log+=o.getTexture()==t; o.setCamera(g.eye()); o.draw(g.{cloud}(1,0)); o.end(); g.shown(o); var n=new {name}(1); n.load(m,new ResourceData<Object>()); g.log+=n.getTexture()==null;'+END
    make = BEGIN+'var b=new BillboardParticleBatch(2); b.setTexture(g.paper()); b.setCamera(g.eye()); g.log=""; var d=g.cloud(3,0); '
    draw = 'b.begin(); b.draw(d); b.draw(g.cloud(2,1)); b.end(); g.shown(b); '
    for mode in OWN:
        for gpu in ('false', 'true'):
            start = f'BillboardParticleBatch({OWN[mode]},{gpu},2'
            yield BILL, f'<init>({ALIGN},boolean,int)', BEGIN+f'var b=new {start}); b.setCamera(g.eye()); g.log+=b.isUseGPU()+","+b.getAlignMode(); g.state(b.getBlendingAttribute()); var d=g.cloud(3,0); '+draw+END
            yield BILL, f'<init>({ALIGN},boolean,int,{BLEND},{DEPTH})', BEGIN+f'var b=new {start},new BlendingAttribute(5,6,0.5f),new DepthTestAttribute(513,true)); b.setCamera(g.eye()); var d=g.cloud(1,0); '+draw+' g.drawn(b);'+END
            yield BILL, 'setUseGpu(boolean)', make+f'b.setAlignMode({OWN[mode]}); b.setUseGpu({gpu}); g.log+=b.isUseGPU(); '+draw+'b.setUseGpu(false); '+draw+END
            yield BILL, f'setAlignMode({ALIGN})', make+f'b.setUseGpu({gpu}); b.setAlignMode({OWN[mode]}); g.log+=b.getAlignMode(); '+draw+f'b.setAlignMode({OWN[mode]}); g.drawn(b);'+END
    yield BILL, 'begin()', make+draw+'b.begin(); g.log+=b.getBufferedCount(); g.shown(b); '+draw+END
    yield BILL, 'getAlignMode()', make+'g.log+=b.getAlignMode();'+END
    yield BILL, 'isUseGPU()', make+'g.log+=b.isUseGPU();'+END
    yield BILL, 'allocParticlesData(int)', make+'b.allocParticlesData(6); '+draw+END
    yield BILL, 'setVertexData()', make+'b.setVertexData(); '+draw+END
    yield BILL, f'getRenderables({ARR},{POOL})', make+'b.begin(); b.draw(g.cloud(8300,0)); b.end(); g.shown(b);'+END
    yield POINT, f'<init>(int,{CONFIG})', BEGIN+'for (var i=3;i<7;i++) { var b=new PointSpriteParticleBatch(1,g.config(i)); b.setTexture(g.paper()); b.setCamera(g.eye()); b.draw(g.dots(1,0)); b.end(); g.drawn(b); }'+END
    yield POINT, f'<init>(int,{CONFIG},{BLEND},{DEPTH})', BEGIN+'var b=new PointSpriteParticleBatch(1,g.config(6),new BlendingAttribute(5,6,0.5f),new DepthTestAttribute(513,true)); b.setTexture(g.paper()); b.setCamera(g.eye()); b.draw(g.dots(1,0)); b.end(); g.shown(b); g.drawn(b);'+END
    yield POINT, f'getRenderables({ARR},{POOL})', BEGIN+'g.kind="WebGL"; var b=new PointSpriteParticleBatch(1); b.setTexture(g.paper()); b.setCamera(g.eye()); b.draw(g.dots(2,0)); b.end(); g.shown(b); g.drawn(b);'+END
    for kind, name in (('Billboard', 'false'), ('PointSprite', 'true')):
        yield P+f'renderers.{kind}Renderer', f'<init>({P}batches.{kind}ParticleBatch)', BEGIN+f'var b=new {kind}ParticleBatch(1); var r=new {kind}Renderer(b); r.set(g.cloud(2,0).controller); r.update(); g.log+=b.getBufferedCount()+","+r.isCompatible(b)+r.isCompatible(g.own())+r.setBatch(null)+r.setBatch(b); r.update(); g.log+=b.getBufferedCount();'+END
    yield BILL+'$Config', '<init>()', 'return new ParticleTrace().holder(2);'
    yield BILL+'$Config', f'<init>(boolean,{ALIGN})', 'return new ParticleTrace().holder(3);'


def resources():
    D, A = SAVED+'$SaveData', SAVED+'$AssetData'
    make = BEGIN+'var r=new ResourceData<Object>("held"); '
    fill = 'var a=r.createSaveData(); var b=r.createSaveData("key"); a.saveAsset("one",Texture.class); b.saveAsset("two",Pixmap.class); a.saveAsset("one",Pixmap.class); b.saveAsset("one",Texture.class); a.save("n",5); a.save("t","text"); a.save("n",6); '
    yield SAVED, '<init>()', BEGIN+'var r=new ResourceData<Object>(); g.log+=r.resource==null; g.kept(r);'+END
    yield SAVED, '<init>(java.lang.Object)', make+'g.log+=r.resource; g.kept(r);'+END
    yield SAVED, 'resource', make+'r.resource="other"; g.log+=r.resource;'+END
    yield SAVED, 'createSaveData()', make+fill+'g.kept(r); g.log+=(r.getSaveData()==a)+","+(a!=b);'+END
    yield SAVED, 'createSaveData(java.lang.String)', make+fill+safe('r.createSaveData("key");')+' r.createSaveData("more"); g.log+=r.getSaveData("key")==b;'+END
    yield SAVED, 'getSaveData()', make+fill+'var c=r.createSaveData(); g.log+=(r.getSaveData()==a)+","+(r.getSaveData()==c); '+safe('r.getSaveData();')+END
    yield SAVED, 'getSaveData(java.lang.String)', make+fill+'g.log+=(r.getSaveData("key")==b)+","+(r.getSaveData("none")==null);'+END
    yield SAVED, 'getAssets()', make+fill+'var l=r.getAssets(); g.log+=l.size+","+(l==r.getAssets()); g.kept(r);'+END
    yield SAVED, 'getAssetDescriptors()', make+fill+'g.needs(r.getAssetDescriptors());'+END
    yield D, '<init>()', BEGIN+'var d=new SaveData(); d.save("k",3); g.log+=d.load("k")+""+(d.loadAsset()==null); '+safe('d.saveAsset("x",Texture.class);')+END
    yield D, f'<init>({SAVED})', make+'var d=new SaveData(r); d.saveAsset("x",Texture.class); g.kept(r); g.log+=d.loadAsset().fileName; '+safe('r.getSaveData();')+END
    yield D, 'saveAsset(java.lang.String,java.lang.Class)', make+fill+'g.kept(r); a.saveAsset("two",Pixmap.class); g.log+=r.getAssets().size;'+END
    yield D, 'save(java.lang.String,java.lang.Object)', make+fill+'a.save("none",null); g.log+=a.load("n")+","+a.load("t")+","+(a.load("none")==null); '+safe('a.save(null,1);')+END
    yield D, 'load(java.lang.String)', make+fill+'g.log+=(a.load("x")==null)+","+a.load("t");'+END
    yield D, 'loadAsset()', make+fill+'g.taken(a); g.taken(a); g.taken(a); g.taken(b); g.taken(b); g.taken(b);'+END
    yield A, '<init>()', 'var d=new AssetData<Texture>(); return (d.filename==null)+","+(d.type==null);'
    yield A, '<init>(java.lang.String,java.lang.Class)', 'var d=new AssetData<Texture>("f",Texture.class); return ""+d.filename+(d.type==Texture.class);'
    yield A, 'filename', 'var d=new AssetData<Texture>("f",Texture.class); d.filename="g"; return d.filename;'
    yield A, 'type', 'var d=new AssetData<Texture>(); d.type=Texture.class; return d.type==Texture.class;'


def fixtures():
    for group in (shaders, settings, buffered, batches, resources):
        yield from group()


def type_checks():
    for i, owner in enumerate(TYPES):
        yield owner, TYPE, f'particleBatchType({i})'


def cases():
    yield from type_checks()
    for i, (owner, member, _) in enumerate(fixtures()):
        yield owner, member, f'particleBatchCase{i}()'


def ts(body):
    body = body.replace('d.type==Texture.class', 'd.type===Texture.class').replace('new ResourceData<Object>', 'new ResourceData').replace('AssetData<Texture>', 'AssetData').replace('for (var i=3;i<7;i++)', 'for (let i=3;i<7;i++)')
    return convert(body)


def helpers(language):
    java = language == 'java'
    if java:
        yield f'static Object particleBatchType(int i) {{ {BEGIN}Object v=g.sample(i); boolean out=g.fits(i,v) && !g.fits(i,new Color()); {END[:-len("return g.settled();")]} return out; }}\n'
    else:
        yield f'function particleBatchType(i:number):any {{ {ts(BEGIN)}const v:any=g.sample(i); const out=g.fits(i,v) && !g.fits(i,new Color()); {ts(END[:-len("return g.settled();")])} return out; }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object particleBatchCase{i}() {{ {body} }}\n' if java else f'function particleBatchCase{i}():any {{ {ts(body)} }}\n'


JAVA = r"""package probes;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.Texture;
import com.badlogic.gdx.graphics.g3d.*;
import com.badlogic.gdx.graphics.g3d.attributes.*;
import com.badlogic.gdx.graphics.g3d.particles.*;
import com.badlogic.gdx.graphics.g3d.particles.ParticleShader.*;
import com.badlogic.gdx.graphics.g3d.particles.batches.*;
import com.badlogic.gdx.graphics.g3d.particles.renderers.*;
import com.badlogic.gdx.graphics.g3d.shaders.BaseShader;
import com.badlogic.gdx.graphics.g3d.utils.*;
import com.badlogic.gdx.graphics.glutils.ShaderProgram;
import com.badlogic.gdx.assets.AssetManager;
import com.badlogic.gdx.assets.AssetDescriptor;
import com.badlogic.gdx.graphics.g3d.model.MeshPart;
import com.badlogic.gdx.math.Vector3;
import com.badlogic.gdx.utils.*;
import java.nio.*;
import java.util.ArrayList;
public class ParticleTrace extends FileModelTrace {
    @Override protected String text(Object value) {
        if (value instanceof String && ((String)value).length() > 60) { String s = (String)value; long sum = 0; for (int i = 0; i < s.length(); i++) sum = (sum * 31 + s.charAt(i)) % 1000003; return s.length() + "#" + sum; }
        if (!(value instanceof Buffer) || value instanceof IntBuffer || ((Buffer)value).limit() < 200) return super.text(value);
        Buffer b = (Buffer)value; double sum = 0;
        for (int i = 0; i < b.limit(); i++) sum += (i % 13 + 1) * (b instanceof ByteBuffer ? ((ByteBuffer)b).get(i) : b instanceof ShortBuffer ? ((ShortBuffer)b).get(i) : ((FloatBuffer)b).get(i));
        return "#" + b.position() + "," + b.limit() + "," + Math.round(sum);
    }
    private final ArrayList<String> types = new ArrayList<>();
    private static int code(String word) {
        switch (word) {
        case "int": return 5124; case "ivec2": return 35667; case "ivec3": return 35668; case "ivec4": return 35669;
        case "sampler2D": return 35678; case "samplerCube": return 35680; case "mat3": return 35675; case "mat4": return 35676; default: return 5126;
        }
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
        if (name.equals("glGetActiveUniform")) ((IntBuffer)a[3]).put(0, code(types.get((Integer)a[1])));
        if (name.equals("glGetUniformLocation")) {
            String key = (String)a[1];
            if (key.contains("[") && uniforms.contains(key.substring(0, key.indexOf('[')))) { if (!uniforms.contains(key)) { uniforms.add(key); types.add("float"); } return uniforms.indexOf(key); }
        }
        return result;
    }
    public Camera eye() { PerspectiveCamera out = new PerspectiveCamera(60, 100, 50); out.position.set(1, 2, 8); out.near = 1; out.far = 20; out.update(); return out; }
    public Material stuff(String kind) { return kind.equals("glass") ? new Material(kind, new BlendingAttribute(true, 770, 771, 0.5f)) : new Material(kind, ColorAttribute.createDiffuse(1, 0.5f, 0.25f, 1)); }
    private BaseShader plain() { return new BaseShader() { @Override public void init() {} @Override public int compareTo(Shader other) { return 0; } @Override public boolean canRender(Renderable item) { return true; } }; }
    private Pool<Renderable> specks() { return new Pool<Renderable>() { @Override protected Renderable newObject() { return new Renderable(); } }; }
    private void show(Renderable item) {
        MeshPart p = item.meshPart; Vector3 at = item.worldTransform.getTranslation(new Vector3());
        log += "{" + p.id + "," + p.offset + "," + p.size + "," + p.primitiveType + "," + n(p.radius) + "," + (item.material == null ? "-" : item.material.id) + "," + (item.environment != null) + "," + (item.shader != null) + "," + item.userData + "," + n(at.x) + "," + n(at.y) + "," + n(at.z) + "}";
        if (p.mesh != null) showMesh(p.mesh);
    }
    private void showMesh(Mesh mesh) {
        float[] v = new float[mesh.getNumVertices() * mesh.getVertexSize() / 4]; short[] o = new short[mesh.getNumIndices()];
        if (v.length > 0) mesh.getVertices(v); if (o.length > 0) mesh.getIndices(o);
        double sum = 0; for (int i = 0; i < v.length; i++) if (Math.abs(v[i]) < 1e14) sum += v[i] * (i % 7 + 1);
        log += "<" + mesh.getVertexSize() + "," + mesh.getNumVertices() + "," + mesh.getNumIndices() + "," + mesh.getMaxVertices() + "," + mesh.getMaxIndices() + "," + Math.round(sum * 100) + ":";
        for (int i = 0; i < Math.min(o.length, 60); i++) log += o[i] + " ";
        for (int i = 0; i < Math.min(v.length, 60); i++) log += n(v[i]) + " ";
        log += ">";
    }
    public ParticleShader.Config config(int i) {
        switch (i) {
        case 0: return new ParticleShader.Config();
        case 1: return new ParticleShader.Config(AlignMode.Screen);
        case 2: return new ParticleShader.Config(AlignMode.ViewPoint);
        case 3: return new ParticleShader.Config(AlignMode.ViewPoint, ParticleType.Billboard);
        case 4: return new ParticleShader.Config(AlignMode.ViewPoint, ParticleType.Point);
        case 5: return new ParticleShader.Config(ParticleType.Billboard);
        case 6: return new ParticleShader.Config(ParticleType.Point);
        default: return new ParticleShader.Config("attribute vec3 a_position;\nuniform mat4 u_viewTrans;\n", "uniform sampler2D u_diffuseTexture;\n");
        }
    }
    public void tell(ParticleShader.Config c) { log += c.align + "," + c.type + "," + c.ignoreUnimplemented + "," + c.defaultCullFace + "," + c.defaultDepthFunc + "," + c.vertexShader + "," + c.fragmentShader + ";"; }
    public Texture paper() { return new Texture(2, 2, Pixmap.Format.RGB565); }
    public RenderContext context() { return new RenderContext(new DefaultTextureBinder(DefaultTextureBinder.ROUNDROBIN, 0)); }
    public ParticleShader shade(Renderable r, ParticleShader.Config c) { return new ParticleShader(r, c); }
    public ParticleShader shade(int form, Renderable r) {
        String prefix = "#define billboard\n";
        switch (form) {
        case 0: return new ParticleShader(r);
        case 1: return new ParticleShader(r, config(2));
        case 2: return new ParticleShader(r, config(0), prefix);
        case 3: return new ParticleShader(r, config(0), prefix, "attribute vec3 a_position;\nuniform mat4 u_projTrans;\n", "uniform sampler2D u_diffuseTexture;\n");
        default: return new ParticleShader(r, config(0), new ShaderProgram("attribute vec3 a_position;\nuniform mat4 u_viewTrans;\n", "void main() {}"));
        }
    }
    public void about(ParticleShader s) {
        log += s.program.getVertexShaderSource().length() + "/" + s.program.getFragmentShaderSource().length() + ":" + s.getDefaultCullFace() + "," + s.getDefaultDepthFunc();
        for (int i = 0; i < 9; i++) log += "," + s.getUniformAlias(i) + "=" + (s.program.isCompiled() ? s.program.fetchUniformLocation(s.getUniformAlias(i), false) : 0);
        log += ";";
    }
    public boolean same(Object a, Object b) { return a.equals(b); }
    public String entry(String name) { BaseShader.Uniform u = name.equals("cameraRight") ? ParticleShader.Inputs.cameraRight : name.equals("regionSize") ? ParticleShader.Inputs.regionSize : name.equals("screenWidth") ? ParticleShader.Inputs.screenWidth : ParticleShader.Inputs.cameraInvDirection; return u.alias + "," + u.materialMask + "," + u.environmentMask + "," + u.overallMask; }
    private BaseShader.Setter setter(String name) {
        switch (name) { case "cameraRight": return ParticleShader.Setters.cameraRight; case "cameraUp": return ParticleShader.Setters.cameraUp; case "cameraInvDirection": return ParticleShader.Setters.cameraInvDirection; case "cameraPosition": return ParticleShader.Setters.cameraPosition; case "screenWidth": return ParticleShader.Setters.screenWidth; default: return ParticleShader.Setters.worldViewTrans; }
    }
    public void sets(String name) {
        Renderable r = spot(false); r.worldTransform.setToTranslation(1, 2, 3);
        BaseShader s = plain(); int id = s.register("u_it", setter(name));
        s.init(new ShaderProgram("attribute vec3 a_position;\nuniform " + (name.equals("worldViewTrans") ? "mat4" : name.equals("screenWidth") ? "float" : "vec3") + " u_it;\n", "void main() {}"), r);
        log = "" + setter(name).isGlobal(s, id) + ";"; Camera c = eye(); c.up.set(0, 2, 1); c.direction.set(1, 0, -1); s.begin(c, context());
        if (!setter(name).isGlobal(s, id)) setter(name).set(s, id, r, null);
        s.end();
    }
    public String holder(int i) { Object o = i == 0 ? new ParticleShader.Inputs() : i == 1 ? new ParticleShader.Setters() : i == 2 ? new BillboardParticleBatch.Config() : new BillboardParticleBatch.Config(true, AlignMode.ViewPoint); return o.getClass().getSimpleName(); }
    private void fill(ParallelArray.FloatChannel c, int count, int phase, float step) { for (int i = 0; i < count * c.strideSize; i++) c.data[i] = ((i * 7 + phase * 3) % 11 - 4) * step; }
    private ParticleControllerRenderData puffs(boolean point, int count, int phase) {
        ParticleController made = new ParticleController(); made.particles = new ParallelArray(Math.max(1, count));
        ParallelArray.FloatChannel place = made.particles.addChannel(ParticleChannels.Position), region = made.particles.addChannel(ParticleChannels.TextureRegion), color = made.particles.addChannel(ParticleChannels.Color), scale = made.particles.addChannel(ParticleChannels.Scale), turn = made.particles.addChannel(ParticleChannels.Rotation2D);
        fill(place, count, phase, 0.5f); fill(region, count, phase, 0.125f); fill(color, count, phase, 0.25f); fill(scale, count, phase, 0.75f);
        for (int i = 0; i < count; i++) { turn.data[i * 2] = i % 2 == 0 ? 1 : 0.6f; turn.data[i * 2 + 1] = i % 2 == 0 ? 0 : 0.8f; }
        made.particles.size = count;
        ParticleControllerRenderData out;
        if (point) { PointSpriteControllerRenderData d = new PointSpriteControllerRenderData(); d.regionChannel = region; d.colorChannel = color; d.scaleChannel = scale; d.rotationChannel = turn; out = d; }
        else { BillboardControllerRenderData d = new BillboardControllerRenderData(); d.regionChannel = region; d.colorChannel = color; d.scaleChannel = scale; d.rotationChannel = turn; out = d; }
        out.controller = made; out.positionChannel = place; return out;
    }
    public BillboardControllerRenderData cloud(int count, int phase) { return (BillboardControllerRenderData)puffs(false, count, phase); }
    public PointSpriteControllerRenderData dots(int count, int phase) { return (PointSpriteControllerRenderData)puffs(true, count, phase); }
    public ParticleSorter flat() { return new ParticleSorter.None(); }
    private Array<Renderable> drawnBy(ParticleBatch b) { Array<Renderable> list = new Array<Renderable>(); b.getRenderables(list, specks()); return list; }
    /** A renderable with one particle, as a batch makes it. */
    public Renderable spot(boolean gpu) {
        BillboardParticleBatch b = new BillboardParticleBatch(AlignMode.Screen, gpu, 1); b.setTexture(paper()); b.setCamera(eye());
        b.draw(cloud(1, 0)); b.end(); Renderable r = drawnBy(b).get(0); r.shader = null; return r;
    }
    public void state(Attribute a) {
        log += Attribute.getAttributeAlias(a.type) + " ";
        if (a instanceof BlendingAttribute) { BlendingAttribute b = (BlendingAttribute)a; log += b.blended + "," + b.sourceFunction + "," + b.destFunction + "," + n(b.opacity) + ";"; }
        else if (a instanceof DepthTestAttribute) { DepthTestAttribute b = (DepthTestAttribute)a; log += b.depthFunc + "," + n(b.depthRangeNear) + "," + n(b.depthRangeFar) + "," + b.depthMask + ";"; }
        else log += (((TextureAttribute)a).textureDescription.texture != null) + ";";
    }
    public void shown(ParticleBatch b) {
        Array<Renderable> list = drawnBy(b); log += "\n" + list.size + ":";
        for (Renderable r : list) { show(r); if (r.meshPart.mesh != null) for (VertexAttribute a : r.meshPart.mesh.getVertexAttributes()) log += a.alias + a.usage + "." + a.numComponents + "." + a.offset + " "; for (Attribute a : r.material) state(a); }
    }
    public void drawn(ParticleBatch b) {
        Array<Renderable> list = drawnBy(b); RenderContext x = context(); x.begin();
        for (Renderable r : list) { log += ShaderProgram.class.isInstance(((BaseShader)r.shader).program) + "" + r.shader.canRender(r); r.shader.begin(eye(), x); r.shader.render(r); r.shader.end(); }
        x.end();
    }
    public ParticleSorter sorter() {
        return new ParticleSorter() {
            @Override public void setCamera(Camera c) { log += "camera" + (c != null) + ";"; super.setCamera(c); }
            @Override public void ensureCapacity(int size) { log += "room" + size + ";"; }
            @Override public <T extends ParticleControllerRenderData> int[] sort(Array<T> list) { log += "sort" + list.size + ";"; return new int[] {2, 0, 1}; }
        };
    }
    public BufferedParticleBatch own() {
        return new BufferedParticleBatch(ParticleControllerRenderData.class) {
            @Override protected void allocParticlesData(int size) { log += "alloc" + size + ";"; }
            @Override protected void flush(int[] offsets) { log += "flush" + bufferedParticlesCount + "/" + renderData.size + "/" + currentCapacity; for (int i = 0; i < bufferedParticlesCount; i++) log += "," + offsets[i]; log += ";"; }
            @Override public void save(AssetManager m, ResourceData r) {} @Override public void load(AssetManager m, ResourceData r) {} @Override public void getRenderables(Array list, Pool pool) {}
        };
    }
    public void kept(ResourceData<?> r) { log += r.getAssets().size + ":"; for (Object a : r.getAssets()) { ResourceData.AssetData d = (ResourceData.AssetData)a; log += clean(d.filename) + (d.type == Texture.class) + ","; } log += ";"; }
    public void taken(ResourceData.SaveData d) { AssetDescriptor a = d.loadAsset(); log += a == null ? "none;" : a.fileName + (a.type == Texture.class) + ";"; }
    public boolean fits(int i, Object v) { return new Class[] {ParticleShader.class, ParticleShader.Config.class, ParticleShader.Inputs.class, ParticleShader.Setters.class, BufferedParticleBatch.class, BillboardParticleBatch.class, PointSpriteParticleBatch.class, BillboardParticleBatch.Config.class, ResourceData.class, ResourceData.SaveData.class, ResourceData.AssetData.class, ResourceData.Configurable.class}[i].isInstance(v); }
    public Object sample(int i) {
        switch (i) {
        case 0: return shade(0, spot(false)); case 1: return config(0); case 2: return new ParticleShader.Inputs(); case 3: return new ParticleShader.Setters(); case 4: return own(); case 5: return new BillboardParticleBatch(1); case 6: return new PointSpriteParticleBatch(1); case 7: return new BillboardParticleBatch.Config();
        case 8: return new ResourceData<Object>(); case 9: return new ResourceData.SaveData(); case 10: return new ResourceData.AssetData<Object>(); default: return new BillboardRenderer();
        }
    }
}
"""

TS = r'''
const BATCH_TYPES:any[]=[ParticleShader,ShaderConfig,ShaderInputs,ShaderSetters,BufferedParticleBatch,BillboardParticleBatch,PointSpriteParticleBatch,BillboardConfig,ResourceData,SaveData,AssetData,Configurable];
export class ParticleTrace extends FileModelTrace {
    text(value:any):string {
        if(typeof value==="string" && value.length>60) { let sum=0; for(let i=0;i<value.length;i++) sum=(sum*31+value.charCodeAt(i))%1000003; return value.length+"#"+sum; }
        if(value===null || typeof value!=="object" || typeof value.limit!=="function" || value.limit()<200) return super.text(value);
        let sum=0; for(let i=0;i<value.limit();i++) sum+=(i%13+1)*value.get(i);
        return "#"+value.position()+","+value.limit()+","+Math.round(sum);
    }
    types:string[]=[];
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
        if(name==="glGetActiveUniform") a[3].put(0,CODES[this.types[a[1]]]??5126);
        if(name==="glGetUniformLocation") {
            const key:string=a[1];
            if(key.includes("[") && this.uniforms.includes(key.substring(0,key.indexOf("[")))) { if(!this.uniforms.includes(key)) { this.uniforms.push(key); this.types.push("float"); } return this.uniforms.indexOf(key); }
        }
        return result;
    }
    eye():any { const out=new SpeckCamera(60,100,50); out.position.set(1,2,8); out.near=1; out.far=20; out.update(); return out; }
    stuff(kind:string):any { return kind==="glass" ? new Material(kind,new BlendingAttribute(true,770,771,0.5)) : new Material(kind,ColorAttribute.createDiffuse(1,0.5,0.25,1)); }
    plain(mark?:string):any { if(mark!==undefined) return super.plain(mark); const out:any=new SpeckShader(), start=out.init; out.init=(program:any,item:any)=>start(program,item); out.compareTo=()=>0; out.canRender=()=>true; return out; }
    specks():any { const out:any=new FlushablePool<any>(); out.newObject=()=>new Renderable(); return out; }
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
    config(i:number):any {
        if(i===0) return new ShaderConfig();
        if(i===1) return new ShaderConfig(AlignMode.Screen);
        if(i===2) return new ShaderConfig(AlignMode.ViewPoint);
        if(i===3) return new ShaderConfig(AlignMode.ViewPoint,ParticleType.Billboard);
        if(i===4) return new ShaderConfig(AlignMode.ViewPoint,ParticleType.Point);
        if(i===5) return new ShaderConfig(ParticleType.Billboard);
        if(i===6) return new ShaderConfig(ParticleType.Point);
        return new ShaderConfig("attribute vec3 a_position;\nuniform mat4 u_viewTrans;\n","uniform sampler2D u_diffuseTexture;\n");
    }
    tell(c:any):void { this.log+=c.align+","+c.type+","+c.ignoreUnimplemented+","+c.defaultCullFace+","+c.defaultDepthFunc+","+c.vertexShader+","+c.fragmentShader+";"; }
    paper():any { return new AssetTexture(2,2,FileFormat.RGB565); }
    context():any { return new SpeckContext(new SpeckBinder(SpeckBinder.ROUNDROBIN,0)); }
    shade(form:any,r:any):any {
        if(typeof form!=="number") return new ParticleShader(form,r);
        const prefix="#define billboard\n";
        if(form===0) return new ParticleShader(r);
        if(form===1) return new ParticleShader(r,this.config(2));
        if(form===2) return new ParticleShader(r,this.config(0),prefix);
        if(form===3) return new ParticleShader(r,this.config(0),prefix,"attribute vec3 a_position;\nuniform mat4 u_projTrans;\n","uniform sampler2D u_diffuseTexture;\n");
        return new ParticleShader(r,this.config(0),new ShaderProgram("attribute vec3 a_position;\nuniform mat4 u_viewTrans;\n","void main() {}"));
    }
    about(s:any):void {
        this.log+=s.program.getVertexShaderSource().length+"/"+s.program.getFragmentShaderSource().length+":"+s.getDefaultCullFace()+","+s.getDefaultDepthFunc();
        for(let i=0;i<9;i++) this.log+=","+s.getUniformAlias(i)+"="+(s.program.isCompiled() ? s.program.fetchUniformLocation(s.getUniformAlias(i),false) : 0);
        this.log+=";";
    }
    same(a:any,b:any):boolean { return a.equals(b); }
    entry(name:string):string { const u=(ShaderInputs as any)[name]; return u.alias+","+u.materialMask+","+u.environmentMask+","+u.overallMask; }
    sets(name:string):void {
        const r=this.spot(false), set=(ShaderSetters as any)[name]; r.worldTransform.setToTranslation(1,2,3);
        const s:any=this.plain(), id=s.register("u_it",set);
        s.init(new ShaderProgram("attribute vec3 a_position;\nuniform "+(name==="worldViewTrans" ? "mat4" : name==="screenWidth" ? "float" : "vec3")+" u_it;\n","void main() {}"),r);
        this.log=""+set.isGlobal(s,id)+";"; const c=this.eye(); c.up.set(0,2,1); c.direction.set(1,0,-1); s.begin(c,this.context());
        if(!set.isGlobal(s,id)) set.set(s,id,r,null);
        s.end();
    }
    holder(i:number):string { return ClassReflection.getSimpleName(i===0 ? ShaderInputs : i===1 ? ShaderSetters : (i===2 ? new BillboardConfig() : new BillboardConfig(true,AlignMode.ViewPoint)) && BillboardConfig); }
    fill(c:any,count:number,phase:number,step:number):void { for(let i=0;i<count*c.strideSize;i++) c.data[i]=((i*7+phase*3)%11-4)*step; }
    cloud(count:number,phase:number):any { return this.puffs(false,count,phase); }
    dots(count:number,phase:number):any { return this.puffs(true,count,phase); }
    flat():any { return new ParticleSorter.None(); }
    puffs(point:boolean,count:number,phase:number):any {
        const made:any=new ParticleController(), all:any=new ParallelArray(Math.max(1,count)); made.particles=all;
        const place=all.addChannel(ParticleChannels.Position), region=all.addChannel(ParticleChannels.TextureRegion), color=all.addChannel(ParticleChannels.Color), scale=all.addChannel(ParticleChannels.Scale), turn=all.addChannel(ParticleChannels.Rotation2D);
        this.fill(place,count,phase,0.5); this.fill(region,count,phase,0.125); this.fill(color,count,phase,0.25); this.fill(scale,count,phase,0.75);
        for(let i=0;i<count;i++) { turn.data[i*2]=i%2===0 ? 1 : 0.6; turn.data[i*2+1]=i%2===0 ? 0 : 0.8; }
        all.size=count;
        const out:any=point ? new PointSpriteControllerRenderData() : new BillboardControllerRenderData();
        out.regionChannel=region; out.colorChannel=color; out.scaleChannel=scale; out.rotationChannel=turn; out.controller=made; out.positionChannel=place; return out;
    }
    drawnBy(b:any):any { const list:any=new FrameList<any>(); b.getRenderables(list,this.specks()); return list; }
    spot(gpu:boolean):any {
        const b=new BillboardParticleBatch(AlignMode.Screen,gpu,1); b.setTexture(this.paper()); b.setCamera(this.eye());
        b.draw(this.cloud(1,0)); b.end(); const r=this.drawnBy(b).get(0); r.shader=null; return r;
    }
    state(a:any):void {
        this.log+=MaterialAttribute.getAttributeAlias(a.type)+" ";
        if(a.sourceFunction!==undefined) this.log+=a.blended+","+a.sourceFunction+","+a.destFunction+","+this.n(a.opacity)+";";
        else if(a.depthFunc!==undefined) this.log+=a.depthFunc+","+this.n(a.depthRangeNear)+","+this.n(a.depthRangeFar)+","+a.depthMask+";";
        else this.log+=(a.textureDescription.texture!==null)+";";
    }
    shown(b:any):void {
        const list=this.drawnBy(b); this.log+="\n"+list.size+":";
        for(let i=0;i<list.size;i++) { const r=list.get(i); this.show(r); const v=r.meshPart.mesh.getVertexAttributes(); for(let k=0;k<v.size();k++) { const a=v.get(k); this.log+=a.alias+a.usage+"."+a.numComponents+"."+a.offset+" "; } for(const it=r.material.iterator();it.hasNext();) this.state(it.next()); }
    }
    drawn(b:any):void {
        const list=this.drawnBy(b), x=this.context(); x.begin();
        for(let i=0;i<list.size;i++) { const r=list.get(i); this.log+=(r.shader.program!==null)+""+r.shader.canRender(r); r.shader.begin(this.eye(),x); r.shader.render(r); r.shader.end(); }
        x.end();
    }
    sorter():any { const s={camera:null as any,setCamera:(c:any)=>{ this.log+="camera"+(c!==null)+";"; s.camera=c; },ensureCapacity:(size:number)=>{ this.log+="room"+size+";"; },sort:(list:any)=>{ this.log+="sort"+list.size+";"; return [2,0,1]; }}; return s; }
    own():any {
        const b:any=new BufferedParticleBatch(); let room=0;
        b.allocParticlesData=(size:number)=>{ this.log+="alloc"+size+";"; };
        const reserve=b.ensureCapacity; b.ensureCapacity=(size:number)=>{ reserve(size); if(size>room) room=size; };
        const reset=b.resetCapacity; b.resetCapacity=()=>{ reset(); room=0; };
        b.flush=(offsets:number[])=>{ const count=b.getBufferedCount(); this.log+="flush"+count+"/"+b.renderData.size+"/"+room; for(let i=0;i<count;i++) this.log+=","+offsets[i]; this.log+=";"; };
        return b;
    }
    kept(r:any):void { const list=r.getAssets(); this.log+=list.size+":"; for(let i=0;i<list.size;i++) { const d=list.get(i); this.log+=this.clean(d.filename)+(ClassReflection.getSimpleName(d.type)==="Texture")+","; } this.log+=";"; }
    taken(d:any):void { const a=d.loadAsset(); this.log+=a===null ? "none;" : a.fileName+(ClassReflection.getSimpleName(a.type)==="Texture")+";"; }
    fits(i:number,v:any):boolean { return ClassReflection.isInstance(BATCH_TYPES[i],v); }
    sample(i:number):any { return i===0 ? this.shade(0,this.spot(false)) : i===4 ? this.own() : i<11 ? new BATCH_TYPES[i](...(i===5||i===6 ? [1] : [])) : new BillboardRenderer(); }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture/ParticleTrace.java').write_text(JAVA)
    M = f'"{ROOT}/modules/gdx/'
    trace = directory/'gl-trace.ts'
    head = (f'import {{ParticleShader, Config as ShaderConfig, Inputs as ShaderInputs, Setters as ShaderSetters, BufferedParticleBatch, BillboardParticleBatch, PointSpriteParticleBatch, ResourceData, SaveData, AssetData, Configurable}} from {M}particlebatches.c";\n'
            f'import {{Config as BillboardConfig, ParticleController, ParallelArray, ParticleSorter, BillboardControllerRenderData, PointSpriteControllerRenderData, BillboardRenderer}} from {M}particles3d.c";\n'
            f'import {{AlignMode, ParticleType, ParticleChannels}} from {M}contracts.c";\n'
            f'import {{PerspectiveCamera as SpeckCamera}} from {M}vector3.c";\n'
            f'import {{RenderContext as SpeckContext, DefaultTextureBinder as SpeckBinder, BaseShader as SpeckShader}} from {M}rendering.c";\n')
    trace.write_text(head+trace.read_text()+TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ParticleTrace gl-trace.ts\n')
    java = 'import probes.ParticleTrace;\n'+''.join(f'import {n.replace("$", ".")};\n' for n in (SHADER, BILL, POINT, SAVED, SAVED+'$SaveData', SAVED+'$AssetData', P+'renderers.BillboardRenderer', P+'renderers.PointSpriteRenderer'))
    return java, f'import {{ParticleTrace}} from "./gl-trace.ts";\nimport {{ParticleShader, BillboardParticleBatch, PointSpriteParticleBatch, ResourceData, SaveData, AssetData}} from {M}particlebatches.c";\nimport {{BillboardRenderer, PointSpriteRenderer}} from {M}particles3d.c";\n'
