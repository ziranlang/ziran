"""3D particle effects written to files and read back, and particles that start on a mesh.
SavingTrace makes the parts of an effect, keeps their assets and reads them again."""
from pathlib import Path

from particle_batch_cases import BEGIN as SPECK_BEGIN, END, ts
from pixmap_cases import FAIL
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
P = 'com.badlogic.gdx.graphics.g3d.particles.'
V, I, E, U = P+'values.', P+'influencers.', P+'emitters.', 'com.badlogic.gdx.utils.'
DATA, MANAGER, JSON, VALUE = P+'ResourceData', 'com.badlogic.gdx.assets.AssetManager', U+'Json', U+'JsonValue'
LOADER = P+'ParticleEffectLoader'
LOAD, SAVE = LOADER+'$ParticleEffectLoadParameter', LOADER+'$ParticleEffectSaveParameter'
FILE, LIST, MODE = 'com.badlogic.gdx.files.FileHandle', U+'Array', U+'JsonWriter$OutputType'
MESH, FLAT, WEIGHT = V+'MeshSpawnShapeValue', V+'UnweightedMeshSpawnShapeValue', V+'WeightMeshSpawnShapeValue'
SHAPE, BOXED = V+'SpawnShapeValue', V+'PrimitiveSpawnShapeValue'
V3, VERTICES, MODEL = 'com.badlogic.gdx.math.Vector3', 'com.badlogic.gdx.graphics.Mesh', 'com.badlogic.gdx.graphics.g3d.Model'
BEGIN = SPECK_BEGIN.replace('ParticleTrace', 'SavingTrace')
IO = (f'write({JSON})', f'read({JSON},{VALUE})')
KEEP = (f'save({MANAGER},{DATA})', f'load({MANAGER},{DATA})')
MODIFIERS = ('spin', 'pull', 'brown', 'tumble', 'polar', 'tangent', 'face')
# A part, and the classes whose fields it writes.
PARTS = {'value': [V+'ParticleValue'], 'number': [V+'NumericValue', V+'ParticleValue'], 'range': [V+'RangedNumericValue'], 'scaled': [V+'ScaledNumericValue', V+'RangedNumericValue'],
         'gradient': [V+'GradientColorValue'], 'point': [SHAPE, BOXED], 'line': [BOXED], 'box': [BOXED], 'tube': [BOXED], 'ball': [V+'EllipseSpawnShapeValue', BOXED],
         'flat': [SHAPE], 'weight': [SHAPE], 'regular': [E+'RegularEmitter', E+'Emitter'], 'size': [I+'SimpleInfluencer'], 'place': [I+'SpawnInfluencer'],
         'tint': [I+'ColorInfluencer$Single'], 'moves': [I+'DynamicsInfluencer', I+'DynamicsModifier'], 'region': [I+'RegionInfluencer'], 'regions': [I+'RegionInfluencer'], 'film': [I+'RegionInfluencer'],
         'controller': [P+'ParticleController'], 'empty': [P+'ParticleController'],
         **{m: [I+'DynamicsModifier']+([I+'DynamicsModifier$Strength'] if m != 'face' else [])+([I+'DynamicsModifier$Angular'] if m in ('tumble', 'polar', 'tangent') else []) for m in MODIFIERS}}


def safe(body):
    return f'try {{ {body} }} {FAIL} '


def written():
    for part, owners in PARTS.items():
        for owner in owners:
            for member in IO:
                yield owner, member, BEGIN+safe(f'g.io("{part}");')+END
    for text, kind, owner in (('{active:true}', 'scaled', V+'ScaledNumericValue'), ('{active:true}', 'number', V+'NumericValue'), ('{}', 'value', V+'ParticleValue'), ('{active:false,colors:[1,2,3]}', 'gradient', V+'GradientColorValue'),
                              ('{minParticleCount:3}', 'regular', E+'Emitter'), ('{}', 'moves', I+'DynamicsInfluencer'), ('{}', 'regions', I+'RegionInfluencer'), ('{}', 'place', I+'SpawnInfluencer'), ('{name:a}', 'empty', P+'ParticleController')):
        yield owner, IO[1], BEGIN+safe(f'g.over("{kind}","{text}");')+END


def shapes():
    for kind, owner in (('any', SHAPE), ('own', BOXED), ('mesh', MESH)):
        yield owner, '<init>()', BEGIN+f'g.plain("{kind}",false);'+END
        yield owner, f'<init>({owner})', BEGIN+f'g.plain("{kind}",true);'+END
    for member in ('init()', 'start()')+KEEP:
        yield SHAPE, member, BEGIN+'g.plain("any",false);'+END
    for form in range(4):
        for kind, owner in (('flat', FLAT), ('weight', WEIGHT)):
            run = BEGIN+safe(f'g.spawn("{kind}",{form},0);')+END
            yield owner, f'spawnAux({V3},float)', run
            yield owner, '<init>()', run
            if kind == 'flat':
                yield owner, f'setMesh({VERTICES},{MODEL})', run
            else:
                yield owner, 'init()', run
                yield owner, 'calculateWeights()', BEGIN+safe(f'g.spawn("{kind}",{form},2);')+END
            again = BEGIN+safe(f'g.spawn("{kind}",{form},1);')+END
            yield owner, 'copy()', again
            yield owner, f'<init>({owner})', again
            yield MESH, f'load({V}ParticleValue)', again
            yield MESH, f'setMesh({VERTICES})', BEGIN+safe(f'g.spawn("{kind}",{form},3);')+END
            yield MESH, f'setMesh({VERTICES},{MODEL})', run
    yield MESH, f'setMesh({VERTICES})', BEGIN+safe('g.unplaced();')+END
    for kind in ('flat', 'weight'):
        yield FLAT if kind == 'flat' else WEIGHT, f'spawnAux({V3},float)', BEGIN+safe(f'g.unset("{kind}");')+END


def kept():
    for part, owner in (('region', I+'RegionInfluencer'), ('atlas', I+'RegionInfluencer'), ('models', I+'ModelInfluencer'), ('model', I+'ModelInfluencer'), ('child', I+'ParticleControllerInfluencer'), ('children', I+'ParticleControllerInfluencer'), ('alone', I+'ParticleControllerInfluencer'),
                        ('on', I+'SpawnInfluencer'), ('on', MESH), ('off', MESH), ('controller', P+'ParticleController'), ('effect', P+'ParticleEffect')):
        for member in KEEP:
            yield owner, member, BEGIN+safe(f'g.keep("{part}");')+END
            if part == 'region':
                yield DATA+'$Configurable', member, BEGIN+safe('g.keep("region");')+END
    for member in IO:
        yield DATA, member, BEGIN+'g.resources();'+END
        yield DATA+'$SaveData', member, BEGIN+'g.resources();'+END
        yield DATA+'$AssetData', member, BEGIN+'g.resources();'+safe('new Json().fromJson(AssetData.class,"{filename:a,type:b.C}");')+END
    yield I+'SimpleInfluencer', 'activateParticles(int,int)', BEGIN+safe('g.simple();')+END


def loader():
    for batches in ('null', 'g.batches("")', 'g.batches("bp")', 'g.batches("pb")'):
        for tail in ('', ',OutputType.minimal,false', ',OutputType.json,true', ',OutputType.javascript,false'):
            run = BEGIN+safe(f'var m=g.shelf(); var p=new ParticleEffectSaveParameter(g.file("fx.p",null),m,{batches}{tail}); g.saved(p,m,{batches});')+END
            yield LOADER, f'save({P}ParticleEffect,{SAVE})', run
            yield LOADER, f'getDependencies({"java.lang.String"},{FILE},{LOAD})', run
            yield SAVE, f'<init>({FILE},{MANAGER},{LIST}'+(f',{MODE},boolean)' if tail else ')'), run
            if not tail:
                for member in ('<init>(com.badlogic.gdx.assets.loaders.FileHandleResolver)', f'loadAsync({MANAGER},java.lang.String,{FILE},{LOAD})', f'loadSync({MANAGER},java.lang.String,{FILE},{LOAD})'):
                    yield LOADER, member, run
                yield LOAD, f'<init>({LIST})', run


def fixtures():
    for group in (written, shapes, kept, loader):
        yield from group()


def type_checks():
    for i, owner in enumerate((MESH, FLAT, WEIGHT, LOADER, LOAD, SAVE, P+'ParticleChannels')):
        yield owner, TYPE, f'new SavingTrace().family({i})'


def cases():
    yield from type_checks()
    for i, (owner, member, _) in enumerate(fixtures()):
        yield owner, member, f'particleSavingCase{i}()'


def helpers(language):
    java = language == 'java'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object particleSavingCase{i}() {{ {body} }}\n' if java else f'function particleSavingCase{i}():any {{ {ts(body)} }}\n'


JAVA = r"""package probes;
import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.assets.*;
import com.badlogic.gdx.assets.loaders.*;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g2d.*;
import com.badlogic.gdx.graphics.g3d.*;
import com.badlogic.gdx.graphics.g3d.particles.*;
import com.badlogic.gdx.graphics.g3d.particles.ParticleEffect;
import com.badlogic.gdx.graphics.g3d.particles.ParticleEffectLoader;
import com.badlogic.gdx.graphics.g3d.particles.batches.*;
import com.badlogic.gdx.graphics.g3d.particles.emitters.*;
import com.badlogic.gdx.graphics.g3d.particles.influencers.*;
import com.badlogic.gdx.graphics.g3d.particles.renderers.*;
import com.badlogic.gdx.graphics.g3d.particles.values.*;
import com.badlogic.gdx.math.*;
import com.badlogic.gdx.utils.*;
import com.badlogic.gdx.utils.Array;
public final class SavingTrace extends ObjectTrace {
    private ScaledNumericValue curve(float v) { ScaledNumericValue s = new ScaledNumericValue(); s.setActive(true); s.setLow(v, v + 1); s.setHigh(v * 2, 0.1f); s.setRelative(v > 2); s.setTimeline(new float[] {0, 0.5f}); s.setScaling(new float[] {1, 0.3f}); return s; }
    private <T extends DynamicsModifier> T modifier(T m) { m.isGlobal = true; if (m instanceof DynamicsModifier.Strength) ((DynamicsModifier.Strength)m).strengthValue.load(curve(3)); if (m instanceof DynamicsModifier.Angular) ((DynamicsModifier.Angular)m).phiValue.load(curve(1)); return m; }
    private <T extends PrimitiveSpawnShapeValue> T boxed(T v) { v.setActive(true); v.setEdges(true); v.setDimensions(1, 2, 0.7f); v.xOffsetValue.setLow(3); return v; }
    private RegularEmitter emitter() { RegularEmitter e = new RegularEmitter(); e.setParticleCount(2, 9); e.setContinuous(false); e.getEmission().load(curve(5)); e.getDelay().setLow(1, 2); return e; }
    private Texture sheet; private TextureAtlas atlas; private Model model, other; private ParticleController first, second; private ParticleEffect effect, spare;
    private Mesh mesh(boolean ordered) { Mesh m = new Mesh(true, 4, ordered ? 6 : 0, VertexAttribute.TexCoords(0), VertexAttribute.Position()); m.setVertices(new float[] {0, 0, 1, 2, 3, 0, 0, 4, 2, 3, 0, 0, 1, 7, 3, 0, 0, 2, -5, 1}); if (ordered) m.setIndices(new short[] {0, 1, 2, 2, 3, 0}); return m; }
    /** Everything that the effects use, made once. */
    private void stock() {
        if (sheet != null) return;
        sheet = paper(); atlas = new TextureAtlas(); atlas.addRegion("a", sheet, 1, 0, 1, 1); atlas.addRegion("b", sheet, 0, 0, 2, 1);
        model = new Model(); model.meshes.add(mesh(false)); model.meshes.add(mesh(true)); other = new Model(); other.meshes.add(mesh(true));
        first = control("one", new ScaleInfluencer()); second = control("two", new ColorInfluencer.Random()); effect = new ParticleEffect(first, second); spare = new ParticleEffect(control("three", new ScaleInfluencer()));
    }
    private ParticleController control(String name, Influencer... all) { return new ParticleController(name, emitter(), new BillboardRenderer(), all); }
    private MeshSpawnShapeValue meshed(String kind) { return kind.equals("flat") ? new UnweightedMeshSpawnShapeValue() : new WeightMeshSpawnShapeValue(); }
    public Json.Serializable part(String name) {
        stock();
        switch (name) {
        case "value": { ParticleValue v = new ParticleValue(); v.setActive(true); return v; }
        case "number": { NumericValue v = new NumericValue(); v.setValue(2.5f); return v; }
        case "range": { RangedNumericValue v = new RangedNumericValue(); v.setLow(0.1f, 7); return v; }
        case "scaled": return curve(2);
        case "gradient": { GradientColorValue v = new GradientColorValue(); v.setColors(new float[] {1, 0, 0.5f, 0, 0.2f, 1}); v.setTimeline(new float[] {0, 1}); return v; }
        case "point": return boxed(new PointSpawnShapeValue());
        case "line": return boxed(new LineSpawnShapeValue());
        case "box": return boxed(new RectangleSpawnShapeValue());
        case "tube": return boxed(new CylinderSpawnShapeValue());
        case "ball": { EllipseSpawnShapeValue v = boxed(new EllipseSpawnShapeValue()); v.setSide(PrimitiveSpawnShapeValue.SpawnSide.top); return v; }
        case "flat": case "weight": { MeshSpawnShapeValue v = meshed(name); v.yOffsetValue.setLow(2, 3); return v; }
        case "regular": return emitter();
        case "size": { ScaleInfluencer v = new ScaleInfluencer(); v.value.load(curve(4)); return v; }
        case "place": return new SpawnInfluencer(boxed(new EllipseSpawnShapeValue()));
        case "tint": { ColorInfluencer.Single v = new ColorInfluencer.Single(); v.alphaValue.load(curve(1)); v.colorValue.setColors(new float[] {0.25f, 0.5f, 1}); return v; }
        case "spin": return modifier(new DynamicsModifier.Rotational2D());
        case "pull": return modifier(new DynamicsModifier.CentripetalAcceleration());
        case "brown": return modifier(new DynamicsModifier.BrownianAcceleration());
        case "tumble": return modifier(new DynamicsModifier.Rotational3D());
        case "polar": return modifier(new DynamicsModifier.PolarAcceleration());
        case "tangent": return modifier(new DynamicsModifier.TangentialAcceleration());
        case "face": return modifier(new DynamicsModifier.FaceDirection());
        case "moves": return new DynamicsInfluencer((DynamicsModifier)part("spin"), (DynamicsModifier)part("face"));
        case "region": return new RegionInfluencer.Single(new TextureRegion(sheet, 0, 0, 1, 2));
        case "regions": { RegionInfluencer v = new RegionInfluencer.Random(new TextureRegion(sheet)); v.add(new TextureRegion(sheet, 1, 0, 1, 1)); return v; }
        case "film": return new RegionInfluencer.Animated();
        case "atlas": { RegionInfluencer v = new RegionInfluencer.Animated(atlas.findRegion("a")); v.add(atlas.findRegion("b")); v.setAtlasName("pack.atlas"); return v; }
        case "models": return new ModelInfluencer.Single(model, other, model);
        case "model": return new ModelInfluencer.Random(other);
        case "child": return new ParticleControllerInfluencer.Single(second);
        case "children": return new ParticleControllerInfluencer.Random(spare.getControllers().first(), second, first);
        case "alone": return new ParticleControllerInfluencer.Single(control("lost"));
        case "on": { SpawnInfluencer v = new SpawnInfluencer(meshed("flat")); ((MeshSpawnShapeValue)v.spawnShapeValue).setMesh(model.meshes.get(1), model); return v; }
        case "off": { SpawnInfluencer v = new SpawnInfluencer(meshed("weight")); ((MeshSpawnShapeValue)v.spawnShapeValue).setMesh(model.meshes.get(1)); return v; }
        case "controller": return control("all", (Influencer)part("atlas"), (Influencer)part("models"), (Influencer)part("child"), (Influencer)part("on"));
        default: return new ParticleController();
        }
    }
    private String json(Object v) { return new Json().toJson(v, Object.class); }
    private Object from(String text) { return new Json().fromJson(Object.class, text); }
    public void io(String name) { String text = json(part(name)); log += text + "\n"; log += json(from(text)).equals(text); }
    public void over(String name, String text) { Json.Serializable v = part(name); v.read(new Json(), new JsonReader().parse(text)); log += json(v); }
    private AssetLoader hand(ObjectMap<String, Object> all) {
        return new SynchronousAssetLoader(finds()) {
            public Array getDependencies(String name, FileHandle file, AssetLoaderParameters p) { return null; }
            public Object load(AssetManager m, String name, FileHandle file, AssetLoaderParameters p) { return all.get(name); }
        };
    }
    private ObjectMap<String, Object> box(String name, Object v) { ObjectMap<String, Object> out = new ObjectMap<String, Object>(); out.put(name, v); return out; }
    private AssetManager lent; private boolean loaded;
    /** A manager that has every asset of the effects. */
    public AssetManager shelf() {
        stock(); AssetManager m = new AssetManager(finds(), false); ObjectMap<String, Object> models = box("m1", model); models.put("m2", other); ObjectMap<String, Object> effects = box("e1", spare); effects.put("e2", effect);
        m.setLoader(Texture.class, hand(box("t1", sheet))); m.setLoader(TextureAtlas.class, hand(box("pack.atlas", atlas))); m.setLoader(Model.class, hand(models)); m.setLoader(ParticleEffect.class, hand(effects));
        m.load("t1", Texture.class); m.load("pack.atlas", TextureAtlas.class); m.load("m1", Model.class); m.load("m2", Model.class); m.load("e1", ParticleEffect.class); m.load("e2", ParticleEffect.class);
        while (!m.update()) {} return m;
    }
    private void held(ResourceData<?> r) { for (Object a : r.getAssets()) { ResourceData.AssetData d = (ResourceData.AssetData)a; log += clean(d.filename).replace("D/", "") + ":" + d.type.getSimpleName() + ","; } log += ";"; }
    public void keep(String name) {
        AssetManager m = shelf(); ResourceData<Object> r = new ResourceData<Object>();
        if (name.equals("effect")) { ParticleEffect e = new ParticleEffect((ParticleController)part("controller"), control("more", (Influencer)part("atlas"))); e.save(m, r); r.resource = e; }
        else { ResourceData.Configurable v = (ResourceData.Configurable)part(name); v.save(m, r); r.resource = v; }
        held(r); String text = json(r); log += text + "\n";
        ResourceData<Object> back = (ResourceData<Object>)from(text); held(back); ((ResourceData.Configurable)back.resource).load(m, back); log += json(back.resource).equals(json(r.resource)); inside(back.resource);
    }
    private void inside(Object v) {
        if (v instanceof ParticleEffect) for (ParticleController c : ((ParticleEffect)v).getControllers()) inside(c);
        if (v instanceof ParticleController) for (Influencer i : ((ParticleController)v).influencers) inside(i);
        if (v instanceof ModelInfluencer) for (Model m : ((ModelInfluencer)v).models) log += m == model ? "1" : m == other ? "2" : "?";
        if (v instanceof ParticleControllerInfluencer) for (ParticleController c : ((ParticleControllerInfluencer)v).templates) log += c.name;
        if (v instanceof SpawnInfluencer) { log += "at"; if (((SpawnInfluencer)v).spawnShapeValue instanceof UnweightedMeshSpawnShapeValue) places(((SpawnInfluencer)v).spawnShapeValue); }
    }
    public void resources() {
        ResourceData<Object> r = new ResourceData<Object>("held"); ResourceData.SaveData a = r.createSaveData(), b = r.createSaveData("key"); a.saveAsset("one", Texture.class); b.saveAsset("two", TextureAtlas.class); a.saveAsset("one", Model.class); a.save("n", 5); b.save("t", "text"); b.save("v", new Vector3(1, 2, 3));
        String text = json(r); log += text; ResourceData<Object> back = (ResourceData<Object>)from(text); held(back); log += back.resource; ResourceData.SaveData c = back.getSaveData(), d = back.getSaveData("key");
        log += c.load("n") + "" + d.load("t") + d.load("v") + c.loadAsset().fileName + c.loadAsset().type.getSimpleName() + (c.loadAsset() == null) + d.loadAsset().fileName + (json(back).equals(text)); r = new ResourceData<Object>(); log += json(r);
    }
    private void places(SpawnShapeValue v) { Vector3 at = new Vector3(); MathUtils.random.setSeed(77); for (int i = 0; i < 6; i++) { v.spawnAux(at, 0.5f); log += v(at) + " "; } }
    private String v(Vector3 v) { return n(v.x) + "," + n(v.y) + "," + n(v.z); }
    public void spawn(String kind, int form, int more) {
        stock(); MeshSpawnShapeValue v = meshed(kind); v.setActive(true); v.xOffsetValue.setActive(true); v.xOffsetValue.setLow(100);
        Mesh m = form == 0 ? model.meshes.get(1) : form == 1 ? model.meshes.get(0) : form == 2 ? new Mesh(true, 3, 3, VertexAttribute.Position()) : mesh(true);
        if (form == 2) { m.setVertices(new float[] {0, 0, 0, 4, 0, 0, 0, 4, 0}); m.setIndices(new short[] {0, 1, 2}); }
        if (more == 3) v.setMesh(m); else v.setMesh(m, model);
        if (more == 1) v = (MeshSpawnShapeValue)v.copy();
        if (more == 2) ((WeightMeshSpawnShapeValue)v).calculateWeights(); else v.init();
        log += v.isActive(); places(v); log += v(v.spawn(new Vector3(), 0.1f));
    }
    public void unplaced() { MeshSpawnShapeValue v = meshed("flat"); v.setMesh(new Mesh(true, 3, 0, VertexAttribute.TexCoords(0))); }
    public void unset(String kind) { meshed(kind).spawnAux(new Vector3(), 0); }
    public void plain(String kind, boolean copy) {
        SpawnShapeValue made;
        if (kind.equals("any")) { SpawnShapeValue from = new Any(null); made = copy ? new Any(from) : from; }
        else if (kind.equals("own")) { Own from = new Own(null); from.setDimensions(4, 5, 6); made = copy ? new Own(from) : from; log += n(((Own)made).getSpawnWidth().getHighMax()); }
        else { Meshed from = new Meshed(null); from.setMesh(mesh(true)); Meshed out = copy ? new Meshed(from) : from; out.setMesh(mesh(true)); made = out; }
        made.xOffsetValue.setActive(true); made.xOffsetValue.setLow(3); made.init(); made.start(); made.save(null, null); if (!kind.equals("mesh")) made.load(null, null); log += made.isActive() + v(made.spawn(new Vector3(), 0.5f)); made.load((ParticleValue)made); log += made.copy() == null;
    }
    static final class Any extends SpawnShapeValue { Any(SpawnShapeValue v) { super(v); } @Override public void spawnAux(Vector3 at, float percent) { at.set(1, 2, percent); } @Override public SpawnShapeValue copy() { return null; } }
    static final class Own extends PrimitiveSpawnShapeValue { Own(PrimitiveSpawnShapeValue v) { super(v); } @Override public void spawnAux(Vector3 at, float percent) { at.set(1, 2, percent); } @Override public SpawnShapeValue copy() { return null; } }
    static final class Meshed extends MeshSpawnShapeValue { Meshed(MeshSpawnShapeValue v) { super(v); } @Override public void spawnAux(Vector3 at, float percent) { at.set(1, 2, percent); } @Override public SpawnShapeValue copy() { return null; } }
    public void simple() { SimpleInfluencer v = new SimpleInfluencer() { @Override public ParticleControllerComponent copy() { return null; } }; v.activateParticles(0, 1); }
    public Array<ParticleBatch<?>> batches(String names) {
        stock(); String was = log; Array<ParticleBatch<?>> out = new Array<ParticleBatch<?>>();
        for (char c : names.toCharArray()) { if (c == 'b') { BillboardParticleBatch b = new BillboardParticleBatch(); b.setTexture(sheet); b.setAlignMode(ParticleShader.AlignMode.ViewPoint); out.add(b); } else { PointSpriteParticleBatch b = new PointSpriteParticleBatch(); b.setTexture(sheet); out.add(b); } }
        log = was; return out;
    }
    /** Saves an effect, then loads it as an app does. */
    public void saved(ParticleEffectLoader.ParticleEffectSaveParameter p, AssetManager m, Array<ParticleBatch<?>> batches) throws java.io.IOException {
        ParticleEffect made = new ParticleEffect((ParticleController)part("controller"), control("more", (Influencer)part("atlas"))); ParticleEffectLoader l = new ParticleEffectLoader(finds()); l.save(made, p); FileHandle f = file("fx.p", null); log += f.readString() + "\n";
        ParticleEffectLoader.ParticleEffectLoadParameter q = new ParticleEffectLoader.ParticleEffectLoadParameter(batches); Array<AssetDescriptor> needs = l.getDependencies("fx.p", f, q);
        for (AssetDescriptor a : needs) log += clean(a.fileName) + a.type.getSimpleName() + (a.params == q) + ","; l.loadAsync(m, "fx.p", f, q);
        for (AssetDescriptor a : needs) { m.setLoader(a.type, hand(box(a.fileName, a.type == Texture.class ? sheet : a.type == TextureAtlas.class ? atlas : a.type == Model.class ? a.fileName.endsWith("1") ? model : other : a.fileName.endsWith("1") ? spare : effect))); m.load(a.fileName, a.type); while (!m.update()) {} }
        ParticleEffect back = l.loadSync(m, "fx.p", f, q); inside(back); log += json(back).equals(json(made));
    }
    @Override public String family(int i) { return new Class[] {MeshSpawnShapeValue.class, UnweightedMeshSpawnShapeValue.class, WeightMeshSpawnShapeValue.class, ParticleEffectLoader.class, ParticleEffectLoader.ParticleEffectLoadParameter.class, ParticleEffectLoader.ParticleEffectSaveParameter.class, ParticleChannels.class}[i].getSimpleName(); }
}
"""

TS = r'''
const SAVED_MODIFIERS:any={spin:"Rotational2D",pull:"CentripetalAcceleration",brown:"BrownianAcceleration",tumble:"Rotational3D",polar:"PolarAcceleration",tangent:"TangentialAcceleration",face:"FaceDirection"};
export class SavingTrace extends ObjectTrace {
    curve(v:number):any { const s=new ScaledNumericValue(); s.setActive(true); s.setLow(v,v+1); s.setHigh(v*2,Math.fround(0.1)); s.setRelative(v>2); s.setTimeline([0,0.5]); s.setScaling([1,Math.fround(0.3)]); return s; }
    boxed(v:any):any { v.setActive(true); v.setEdges(true); v.setDimensions(1,2,Math.fround(0.7)); v.xOffsetValue.setLow(3); return v; }
    emitter():any { const e:any=new RegularEmitter(); e.setParticleCount(2,9); e.setContinuous(false); e.getEmission().load(this.curve(5)); e.getDelay().setLow(1,2); return e; }
    keptSheet:any=null; keptAtlas:any=null; keptModel:any=null; keptOther:any=null; keptFirst:any=null; keptSecond:any=null; keptEffect:any=null; spareEffect:any=null;
    grid(ordered:boolean):any { const m:any=new Mesh(true,4,ordered ? 6 : 0,VertexAttribute.TexCoords(0),VertexAttribute.Position()); m.setVertices([0,0,1,2,3,0,0,4,2,3,0,0,1,7,3,0,0,2,-5,1]); if(ordered) m.setIndices([0,1,2,2,3,0]); return m; }
    stock():void {
        if(this.keptSheet!==null) return;
        this.keptSheet=this.paper(); this.keptAtlas=new TextureAtlas(); this.keptAtlas.addRegion("a",this.keptSheet,1,0,1,1); this.keptAtlas.addRegion("b",this.keptSheet,0,0,2,1);
        this.keptModel=new Model(); this.keptModel.meshes.add(this.grid(false)); this.keptModel.meshes.add(this.grid(true)); this.keptOther=new Model(); this.keptOther.meshes.add(this.grid(true));
        this.keptFirst=this.control("one",new ScaleInfluencer()); this.keptSecond=this.control("two",new ColorInfluencer.Random()); this.keptEffect=new ParticleEffect(this.keptFirst,this.keptSecond); this.spareEffect=new ParticleEffect(this.control("three",new ScaleInfluencer()));
    }
    control(name:string,...all:any[]):any { return new ParticleController(name,this.emitter(),new BillboardRenderer(),all); }
    meshed(kind:string):any { return kind==="flat" ? new UnweightedMeshSpawnShapeValue() : new WeightMeshSpawnShapeValue(); }
    part(name:string):any {
        this.stock();
        if(SAVED_MODIFIERS[name]!==undefined) { const m=new (DynamicsModifier as any)[SAVED_MODIFIERS[name]](); m.isGlobal=true; if(name!=="face") m.strengthValue.load(this.curve(3)); if(m.phiValue!==undefined) m.phiValue.load(this.curve(1)); return m; }
        let v:any;
        switch(name) {
        case "value": v=new ParticleValue(); v.setActive(true); return v;
        case "number": v=new NumericValue(); v.setValue(2.5); return v;
        case "range": v=new RangedNumericValue(); v.setLow(Math.fround(0.1),7); return v;
        case "scaled": return this.curve(2);
        case "gradient": v=new GradientColorValue(); v.setColors([1,0,0.5,0,Math.fround(0.2),1]); v.setTimeline([0,1]); return v;
        case "point": return this.boxed(new PointSpawnShapeValue());
        case "line": return this.boxed(new LineSpawnShapeValue());
        case "box": return this.boxed(new RectangleSpawnShapeValue());
        case "tube": return this.boxed(new CylinderSpawnShapeValue());
        case "ball": v=this.boxed(new EllipseSpawnShapeValue()); v.setSide(SpawnSide.top); return v;
        case "flat": case "weight": v=this.meshed(name); v.yOffsetValue.setLow(2,3); return v;
        case "regular": return this.emitter();
        case "size": v=new ScaleInfluencer(); v.value.load(this.curve(4)); return v;
        case "place": return new SpawnInfluencer(this.boxed(new EllipseSpawnShapeValue()));
        case "tint": v=new ColorInfluencer.Single(); v.alphaValue.load(this.curve(1)); v.colorValue.setColors([0.25,0.5,1]); return v;
        case "moves": return new DynamicsInfluencer(this.part("spin"),this.part("face"));
        case "region": return new RegionInfluencer.Single(new TextureRegion(this.keptSheet,0,0,1,2));
        case "regions": v=new RegionInfluencer.Random(new TextureRegion(this.keptSheet)); v.add(new TextureRegion(this.keptSheet,1,0,1,1)); return v;
        case "film": return new RegionInfluencer.Animated();
        case "atlas": v=new RegionInfluencer.Animated(this.keptAtlas.findRegion("a")); v.add(this.keptAtlas.findRegion("b")); v.setAtlasName("pack.atlas"); return v;
        case "models": return new ModelInfluencer.Single(this.keptModel,this.keptOther,this.keptModel);
        case "model": return new ModelInfluencer.Random(this.keptOther);
        case "child": return new ParticleControllerInfluencer.Single(this.keptSecond);
        case "children": return new ParticleControllerInfluencer.Random(this.spareEffect.getControllers().first(),this.keptSecond,this.keptFirst);
        case "alone": return new ParticleControllerInfluencer.Single(this.control("lost"));
        case "on": v=new SpawnInfluencer(this.meshed("flat")); v.spawnShapeValue.setMesh(this.keptModel.meshes.get(1),this.keptModel); return v;
        case "off": v=new SpawnInfluencer(this.meshed("weight")); v.spawnShapeValue.setMesh(this.keptModel.meshes.get(1)); return v;
        case "controller": return this.control("all",this.part("atlas"),this.part("models"),this.part("child"),this.part("on"));
        default: return new ParticleController();
        }
    }
    json(v:any):string { return new Json().toJson(v,Object); }
    from(text:string):any { return new Json().fromJson(Object,text); }
    io(name:string):void { const text=this.json(this.part(name)); this.log+=text+"\n"; this.log+=this.json(this.from(text))===text; }
    over(name:string,text:string):void { const v=this.part(name); v.read(new Json(),new JsonReader().parse(text)); this.log+=this.json(v); }
    hand(all:any):any { const l:any=new SynchronousAssetLoader(this.finds()); l.getDependencies=()=>null; l.load=(m:any,name:string)=>all[name]; return l; }
    shelf():any {
        this.stock(); const m:any=new AssetManager(this.finds(),false);
        m.setLoader(AssetTexture,this.hand({t1:this.keptSheet})); m.setLoader(TextureAtlas,this.hand({"pack.atlas":this.keptAtlas})); m.setLoader(Model,this.hand({m1:this.keptModel,m2:this.keptOther})); m.setLoader(ParticleEffect,this.hand({e1:this.spareEffect,e2:this.keptEffect}));
        m.load("t1",AssetTexture); m.load("pack.atlas",TextureAtlas); m.load("m1",Model); m.load("m2",Model); m.load("e1",ParticleEffect); m.load("e2",ParticleEffect);
        for(let turn=0;turn<50&&!m.update();turn++) {} return m;
    }
    owned(r:any):void { const list=r.getAssets(); for(let i=0;i<list.size;i++) { const d=list.get(i); this.log+=this.clean(d.filename).split("D/").join("")+":"+ClassReflection.getSimpleName(d.type)+","; } this.log+=";"; }
    keep(name:string):void {
        const m=this.shelf(), r:any=new ResourceData<any>();
        if(name==="effect") { const e:any=new ParticleEffect(this.part("controller"),this.control("more",this.part("atlas"))); e.save(m,r); r.resource=e; }
        else { const v=this.part(name); v.save(m,r); r.resource=v; }
        this.owned(r); const text=this.json(r); this.log+=text+"\n";
        const back=this.from(text); this.owned(back); back.resource.load(m,back); this.log+=this.json(back.resource)===this.json(r.resource); this.inside(back.resource);
    }
    inside(v:any):void {
        const is=(type:any)=>ClassReflection.isInstance(type,v);
        if(is(ParticleEffect)) { const all=v.getControllers(); for(let i=0;i<all.size;i++) this.inside(all.get(i)); }
        if(is(ParticleController)) for(let i=0;i<v.influencers.size;i++) this.inside(v.influencers.get(i));
        if(is(ModelInfluencer)) for(let i=0;i<v.models.size;i++) { const m=v.models.get(i); this.log+=m===this.keptModel ? "1" : m===this.keptOther ? "2" : "?"; }
        if(is(ParticleControllerInfluencer)) for(let i=0;i<v.templates.size;i++) this.log+=v.templates.get(i).name;
        if(is(SpawnInfluencer)) { this.log+="at"; if(ClassReflection.isInstance(UnweightedMeshSpawnShapeValue,v.spawnShapeValue)) this.places(v.spawnShapeValue); }
    }
    resources():void {
        let r:any=new ResourceData<any>("held"); const a=r.createSaveData(), b=r.createSaveData("key"); a.saveAsset("one",AssetTexture); b.saveAsset("two",TextureAtlas); a.saveAsset("one",Model); a.save("n",5); b.save("t","text"); b.save("v",new Vector3(1,2,3));
        const text=this.json(r); this.log+=text; const back=this.from(text); this.owned(back); this.log+=back.resource; const c=back.getSaveData(), d=back.getSaveData("key");
        this.log+=c.load("n")+""+d.load("t")+d.load("v").toString()+c.loadAsset().fileName+ClassReflection.getSimpleName(c.loadAsset().type)+(c.loadAsset()===null)+d.loadAsset().fileName+(this.json(back)===text); r=new ResourceData<any>(); this.log+=this.json(r);
    }
    places(v:any):void { const at:any=new Vector3(); (MathUtils as any).random.setSeed(77); for(let i=0;i<6;i++) { v.spawnAux(at,0.5); this.log+=this.point(at)+" "; } }
    point(v:any):string { return this.n(v.x)+","+this.n(v.y)+","+this.n(v.z); }
    spawn(kind:string,form:number,more:number):void {
        this.stock(); let v=this.meshed(kind); v.setActive(true); v.xOffsetValue.setActive(true); v.xOffsetValue.setLow(100);
        const m:any=form===0 ? this.keptModel.meshes.get(1) : form===1 ? this.keptModel.meshes.get(0) : form===2 ? new Mesh(true,3,3,VertexAttribute.Position()) : this.grid(true);
        if(form===2) { m.setVertices([0,0,0,4,0,0,0,4,0]); m.setIndices([0,1,2]); }
        if(more===3) v.setMesh(m); else v.setMesh(m,this.keptModel);
        if(more===1) v=v.copy();
        if(more===2) v.calculateWeights(); else v.init();
        this.log+=v.isActive(); this.places(v); this.log+=this.point(v.spawn(new Vector3(),Math.fround(0.1)));
    }
    unplaced():void { this.meshed("flat").setMesh(new Mesh(true,3,0,VertexAttribute.TexCoords(0))); }
    unset(kind:string):void { this.meshed(kind).spawnAux(new Vector3(),0); }
    shape(...given:any[]):any {
        if(given.length<2) return (super.shape as any)(...given);
        const v=new given[0](...(given[1]===null ? [] : [given[1]])); v.spawnAux=(at:any,percent:number)=>{ at.set(1,2,percent); }; v.copy=()=>null; return v;
    }
    plain(...given:any[]):any {
        if(given.length<2) return (super.plain as any)(...given);
        const kind=given[0], copy=given[1], type:any=kind==="any" ? SpawnShapeValue : kind==="own" ? PrimitiveSpawnShapeValue : MeshSpawnShapeValue, from=this.shape(type,null);
        if(kind==="own") from.setDimensions(4,5,6); if(kind==="mesh") from.setMesh(this.grid(true));
        const made=copy ? this.shape(type,from) : from; if(kind==="mesh") made.setMesh(this.grid(true)); if(kind==="own") this.log+=this.n(made.getSpawnWidth().getHighMax());
        made.xOffsetValue.setActive(true); made.xOffsetValue.setLow(3); made.init(); made.start(); made.save(null,null); if(kind!=="mesh") made.load(null,null); this.log+=made.isActive()+this.point(made.spawn(new Vector3(),0.5)); made.load(made); this.log+=made.copy()===null;
    }
    simple():void { const v:any=new SimpleInfluencer(); v.activateParticles(0,1); }
    batches(names:string):any {
        this.stock(); const was=this.log, out:any=new FrameList<any>();
        for(const c of names.split("")) { const b:any=c==="b" ? new BillboardParticleBatch() : new PointSpriteParticleBatch(); b.setTexture(this.keptSheet); if(c==="b") b.setAlignMode(AlignMode.ViewPoint); out.add(b); }
        this.log=was; return out;
    }
    saved(p:any,m:any,batches:any):void {
        const made:any=new ParticleEffect(this.part("controller"),this.control("more",this.part("atlas"))), l:any=new ParticleEffectLoader(this.finds()); l.save(made,p); const f=this.file("fx.p",null); this.log+=f.readString()+"\n";
        const q=new ParticleEffectLoadParameter(batches), needs=l.getDependencies("fx.p",f,q);
        for(let i=0;i<needs.size;i++) { const a=needs.get(i); this.log+=this.clean(a.fileName)+ClassReflection.getSimpleName(a.type)+(a.params===q)+","; } l.loadAsync(m,"fx.p",f,q);
        for(let i=0;i<needs.size;i++) { const a=needs.get(i), one=a.fileName.endsWith("1"), held:any={}; held[a.fileName]=a.type===AssetTexture ? this.keptSheet : a.type===TextureAtlas ? this.keptAtlas : a.type===Model ? (one ? this.keptModel : this.keptOther) : (one ? this.spareEffect : this.keptEffect); m.setLoader(a.type,this.hand(held)); m.load(a.fileName,a.type); for(let turn=0;turn<50&&!m.update();turn++) {} }
        const back=l.loadSync(m,"fx.p",f,q); this.inside(back); this.log+=this.json(back)===this.json(made);
    }
    family(i:number):string { return ClassReflection.getSimpleName(([MeshSpawnShapeValue,UnweightedMeshSpawnShapeValue,WeightMeshSpawnShapeValue,ParticleEffectLoader,ParticleEffectLoadParameter,ParticleEffectSaveParameter,ParticleChannels] as any[])[i]); }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture/SavingTrace.java').write_text(JAVA)
    M = f'"{ROOT}/modules/gdx/'
    trace = directory/'gl-trace.ts'
    values = ('ParticleValue NumericValue RangedNumericValue ScaledNumericValue GradientColorValue PointSpawnShapeValue LineSpawnShapeValue RectangleSpawnShapeValue CylinderSpawnShapeValue EllipseSpawnShapeValue '
              'SpawnShapeValue PrimitiveSpawnShapeValue MeshSpawnShapeValue UnweightedMeshSpawnShapeValue WeightMeshSpawnShapeValue SpawnSide TextureAtlas TextureRegion').split()
    parts = ('ParticleEffect RegularEmitter ScaleInfluencer SimpleInfluencer SpawnInfluencer ColorInfluencer DynamicsInfluencer DynamicsModifier RegionInfluencer ModelInfluencer ParticleControllerInfluencer').split()
    head = (f'import {{{", ".join(values)}}} from {M}contracts.c";\nimport {{{", ".join(parts)}}} from {M}particles3d.c";\n'
            f'import {{ParticleEffectLoader, ParticleEffectLoadParameter, ParticleEffectSaveParameter}} from {M}particlebatches.c";\n'
            f'import {{Model, VertexAttribute}} from {M}records.c";\nimport {{Mesh}} from {M}records.c";\nimport {{MathUtils}} from {M}math.c";\n')
    trace.write_text(head+trace.read_text()+TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.SavingTrace gl-trace.ts\n')
    java = 'import probes.SavingTrace;\n'+''.join(f'import {n.replace("$", ".")};\n' for n in (LOAD, SAVE))
    return java, f'import {{SavingTrace}} from "./gl-trace.ts";\nimport {{ParticleEffectLoadParameter, ParticleEffectSaveParameter}} from {M}particlebatches.c";\n'
