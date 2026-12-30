"""3D particle controllers: emitters, influencers, renderers, effects and systems."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
P = 'com.badlogic.gdx.graphics.g3d.particles.'
I, R = P + 'influencers.', P + 'renderers.'
CONTROL, EFFECT, SYSTEM, PART = (P + n for n in ('ParticleController', 'ParticleEffect', 'ParticleSystem', 'ParticleControllerComponent'))
EMITTER, REGULAR = P + 'emitters.Emitter', P + 'emitters.RegularEmitter'
SIMPLE, SCALE, SPAWN, COLOR, DYN, MOD, REGION, MODEL, CHILD, FINAL = (I + n for n in ('SimpleInfluencer', 'ScaleInfluencer', 'SpawnInfluencer', 'ColorInfluencer', 'DynamicsInfluencer', 'DynamicsModifier', 'RegionInfluencer', 'ModelInfluencer', 'ParticleControllerInfluencer', 'ParticleControllerFinalizerInfluencer'))
RENDER, BILL, POINT, INSTANCE, CHILDREN = (R + n for n in ('ParticleControllerRenderer', 'BillboardRenderer', 'PointSpriteRenderer', 'ModelInstanceRenderer', 'ParticleControllerControllerRenderer'))
BATCH, MODELS = P + 'batches.ParticleBatch', P + 'batches.ModelInstanceParticleBatch'
TEX, TR, ATLAS = 'com.badlogic.gdx.graphics.Texture', 'com.badlogic.gdx.graphics.g2d.TextureRegion', 'com.badlogic.gdx.graphics.g2d.TextureAtlas'
V3, Q, M4, ARR = 'com.badlogic.gdx.math.Vector3', 'com.badlogic.gdx.math.Quaternion', 'com.badlogic.gdx.math.Matrix4', 'com.badlogic.gdx.utils.Array'
RANGED, SCALED = P + 'values.RangedNumericValue', P + 'values.ScaledNumericValue'
MODE = REGULAR + '$EmissionMode'
MODS = {'face': 'FaceDirection', 'spin': 'Rotational2D', 'pull': 'CentripetalAcceleration', 'brown': 'BrownianAcceleration', 'tumble': 'Rotational3D', 'polar': 'PolarAcceleration', 'tangent': 'TangentialAcceleration'}
ANGLED, STRONG = ('tumble', 'polar', 'tangent'), ('spin', 'pull', 'brown', 'tumble', 'polar', 'tangent')
TYPES = [PART, EMITTER, REGULAR, I + 'Influencer', SIMPLE, SCALE, SPAWN, COLOR, COLOR + '$Random', COLOR + '$Single', DYN, MOD, MOD + '$Strength', MOD + '$Angular'] + [f'{MOD}${n}' for n in MODS.values()] + \
        [REGION, REGION + '$Single', REGION + '$Random', REGION + '$Animated', REGION + '$AspectTextureRegion', MODEL, MODEL + '$Single', MODEL + '$Random', CHILD, CHILD + '$Single', CHILD + '$Random', FINAL,
         RENDER, BILL, POINT, INSTANCE, CHILDREN, BATCH, MODELS, CONTROL, EFFECT, SYSTEM]
HOOKS = ('init()', 'allocateChannels()', 'activateParticles(int,int)', 'update()')
# Each influencer: its word in a script, its class, and the hooks that the class defines.
PARTS = [('place', SPAWN, HOOKS[:3] + ('start()',)), ('size', SCALE, HOOKS[2:3]), ('size', SIMPLE, HOOKS[1:2] + HOOKS[3:]),
         ('tint', COLOR + '$Single', HOOKS[1:]), ('hue', COLOR + '$Random', HOOKS[1:3]), ('hue', COLOR, HOOKS[1:2]),
         ('one', REGION + '$Single', HOOKS[:1]), ('any', REGION + '$Random', HOOKS[2:3]), ('film', REGION + '$Animated', HOOKS[1:2] + HOOKS[3:]), ('one', REGION, HOOKS[1:2]),
         ('model', MODEL + '$Single', HOOKS[:1]), ('models', MODEL + '$Random', HOOKS[:1] + HOOKS[2:3] + ('killParticles(int,int)',)), ('model', MODEL, HOOKS[1:2]),
         ('child', CHILD + '$Single', HOOKS[:1] + HOOKS[2:3] + ('killParticles(int,int)',)), ('children', CHILD + '$Random', HOOKS[:1] + HOOKS[2:3] + ('killParticles(int,int)', 'dispose()')),
         ('child', CHILD, HOOKS[1:2] + ('end()', 'dispose()'))]
RUNS = ['init;start;u100;u100;u300;u50', 'init;start;u700;u900;u200;copy;init;start;u400', 'init;start;u250;live 1 2;u0;kill 0 1;end;u100;reset;u333', 'init;turn;start;u200;u200;init;start;u100;dispose;u100']


def type_checks():
    for i, owner in enumerate(TYPES):
        yield owner, '@type', f'ParticleProbe.type({i})'


def cases():
    yield from type_checks()
    for word, owner, hooks in PARTS:
        spec = word if word == 'place' else f'place,{word}'
        for run in RUNS:
            for hook in hooks:
                yield owner, hook, f'ParticleProbe.run("{spec}",0,"{run}")'
    for word, owner, hooks in PARTS:
        copied = owner if owner not in (SIMPLE, COLOR, REGION, MODEL, CHILD) else None
        if copied:
            yield owner, 'copy()', f'ParticleProbe.run("place,{word}",1,"copy;init;start;u200;u300")'
            yield owner, '<init>()', f'ParticleProbe.part("{word}",0)'
            if word != 'hue':
                yield owner, f'<init>({owner})', f'ParticleProbe.part("{word}",1)'
        else:
            yield owner, '<init>()', f'ParticleProbe.base("{owner.split(".")[-1]}",0)'
            if owner != COLOR:
                yield owner, f'<init>({owner})', f'ParticleProbe.base("{owner.split(".")[-1]}",1)'
    yield SPAWN, f'<init>({P}values.SpawnShapeValue)', 'ParticleProbe.part("place",2)'
    yield SPAWN, 'spawnShapeValue', 'ParticleProbe.part("place",2)'
    for owner, field, word in ((SIMPLE, 'value', 'size'), (COLOR + '$Single', 'alphaValue', 'tint'), (COLOR + '$Single', 'colorValue', 'tint'), (DYN, 'velocities', 'move:spin+pull')):
        yield owner, field, f'ParticleProbe.part("{word}",1)'
    yield COLOR + '$Single', f'set({COLOR}$Single)', 'ParticleProbe.part("tint",1)'
    for word, name in MODS.items():
        owner = f'{MOD}${name}'
        for flag in ('', '!'):
            spec = 'place,move:' + ('polar+' if word == 'face' else '') + word + flag
            for run in RUNS:
                for hook in ('allocateChannels()', 'update()'):
                    yield owner, hook, f'ParticleProbe.run("{spec}",0,"turn;{run}")'
                for hook in ('allocateChannels()', 'activateParticles(int,int)'):
                    if word in STRONG:
                        yield MOD + '$Strength', hook, f'ParticleProbe.run("{spec}",0,"turn;{run}")'
                    if word in ANGLED:
                        yield MOD + '$Angular', hook, f'ParticleProbe.run("{spec}",0,"turn;{run}")'
        yield owner, 'copy()', f'ParticleProbe.part("move:{word}!",1)'
        yield owner, '<init>()', f'ParticleProbe.part("move:{word}",0)'
        yield owner, f'<init>({owner})', f'ParticleProbe.part("move:{word}!",3)'
    yield MOD, 'allocateChannels()', f'ParticleProbe.run("place,move:spin",0,"{RUNS[0]}")'
    yield MOD, 'isGlobal', 'ParticleProbe.part("move:polar!",1)'
    for field, owner in (('strengthValue', 'Strength'), ('thetaValue', 'Angular'), ('phiValue', 'Angular')):
        yield f'{MOD}${owner}', field, 'ParticleProbe.part("move:tangent",1)'
    for name in ('Strength', 'Angular'):
        yield f'{MOD}${name}', '<init>()', f'ParticleProbe.base("{name}",0)'
        yield f'{MOD}${name}', f'<init>({MOD}${name})', f'ParticleProbe.base("{name}",1)'
    yield MOD, '<init>()', 'ParticleProbe.base("DynamicsModifier",0)'
    yield MOD, f'<init>({MOD})', 'ParticleProbe.base("DynamicsModifier",1)'
    yield I + 'Influencer', '<init>()', 'ParticleProbe.base("Influencer",0)'
    yield PART, '<init>()', 'ParticleProbe.base("ParticleControllerComponent",0)'
    for hook in ('activateParticles(int,int)', 'killParticles(int,int)', 'update()', 'init()', 'start()', 'end()', 'dispose()', 'allocateChannels()', f'set({CONTROL})', 'save(com.badlogic.gdx.assets.AssetManager,' + P + 'ResourceData)', 'load(com.badlogic.gdx.assets.AssetManager,' + P + 'ResourceData)', 'write(com.badlogic.gdx.utils.Json)', 'read(com.badlogic.gdx.utils.Json,com.badlogic.gdx.utils.JsonValue)', 'copy()'):
        yield PART, hook, 'ParticleProbe.base("ParticleControllerComponent",0)'
    for spec in ('move:spin', 'move:tumble', 'move:polar+pull', 'move:tangent+spin+brown', 'move:tumble+polar+face', 'move:'):
        for run in RUNS:
            for hook in HOOKS + (f'set({CONTROL})',):
                yield DYN, hook, f'ParticleProbe.run("place,{spec}",0,"{run}")'
        yield DYN, 'copy()', f'ParticleProbe.run("place,{spec}",0,"copy;init;start;u200;u300")'
        yield DYN, f'<init>({MOD}[])', f'ParticleProbe.part("{spec}",0)'
        yield DYN, f'<init>({DYN})', f'ParticleProbe.part("{spec}",1)'
    yield DYN, '<init>()', 'ParticleProbe.part("move:",0)'
    for run in RUNS:
        for hook in HOOKS[:2] + HOOKS[3:] + ('copy()', '<init>()'):
            for spec in ('place,child,last', 'place,children,last', 'place,size,child,last', 'place,move:tumble,size,children,last'):
                yield FINAL, hook, f'ParticleProbe.run("{spec}",3,"{run}")'
    yield FINAL, 'init()', 'ParticleProbe.run("place,last",0,"init")'
    # Emitters
    fields = ('minParticleCount', 'maxParticleCount', 'percent')
    for form in range(8):
        for run in ('init;start;u100;u100;u100;u100', 'init;start;u900;u900;u900;u900;u900', 'init;start;u2500;u10;u600;end;u10', 'init;start;copy;init;u300;u300', 'start;init;u40;u40;u40;u40;u500'):
            for hook in HOOKS + ('start()', 'isComplete()', 'getPercentComplete()', 'copy()'):
                yield REGULAR, hook, f'ParticleProbe.run("place",{form},"{run}")'
            for name in fields + ('init()', 'end()'):
                yield EMITTER, name, f'ParticleProbe.run("place",{form},"{run}")'
        for name in ('getDelay()', 'getDuration()', 'getEmission()', 'getLife()', 'getLifeOffset()', 'getEmissionMode()', 'isContinuous()', 'setContinuous(boolean)', f'setEmissionMode({MODE})', 'delayValue', 'durationValue', 'emissionValue', 'lifeValue', 'lifeOffsetValue', '<init>()', f'<init>({REGULAR})', f'set({REGULAR})'):
            yield REGULAR, name, f'ParticleProbe.emission({form})'
        for name in ('getMinParticleCount()', 'getMaxParticleCount()', 'setMinParticleCount(int)', 'setMaxParticleCount(int)', 'setParticleCount(int,int)'):
            yield EMITTER, name, f'ParticleProbe.emission({form})'
    for name in ('<init>()', 'isComplete()'):
        yield EMITTER, name, 'ParticleProbe.base("Emitter",0)'
    for name in (f'<init>({EMITTER})', f'set({EMITTER})'):
        yield EMITTER, name, 'ParticleProbe.base("Emitter",1)'
    # Pictures and models
    for form in range(4):
        for name in ('Single', 'Random', 'Animated'):
            owner = f'{REGION}${name}'
            yield owner, ('<init>()', f'<init>({TR})', f'<init>({TEX})', f'<init>({owner})')[form], f'ParticleProbe.region("{name}",{form})'
    for sig, form in (('<init>(int)', 2), (f'<init>({TR}[])', 3), (f'<init>({TEX})', 4)):
        yield REGION, sig, f'ParticleProbe.base("RegionInfluencer",{form})'
    for name in ('regions', 'atlasName', 'clear()', 'setAtlasName(java.lang.String)', f'add({TR}[])'):
        yield REGION, name, 'ParticleProbe.region("Single",4)'
    ASPECT = REGION + '$AspectTextureRegion'
    for form, sig in enumerate(('<init>()', f'<init>({TR})', f'<init>({ASPECT})', f'set({TR})', f'set({ASPECT})', f'updateUV({ATLAS})', f'updateUV({ATLAS})')):
        yield ASPECT, sig, f'ParticleProbe.aspect({form})'
        for name in ('u', 'v', 'u2', 'v2', 'halfInvAspectRatio', 'imageName'):
            yield ASPECT, name, f'ParticleProbe.aspect({form})'
    for owner, item, field in ((MODEL, 'com.badlogic.gdx.graphics.g3d.Model', 'models'), (CHILD, CONTROL, 'templates')):
        short = owner.split('.')[-1]
        for form in range(4):
            yield owner, field, f'ParticleProbe.held("{short}",{form})'
        yield owner, f'<init>({item}[])', f'ParticleProbe.base("{short}",2)'
        for name in ('Single', 'Random'):
            yield f'{owner}${name}', f'<init>({item}[])', f'ParticleProbe.held("{short}",{2 if name == "Single" else 3})'
    # Controllers
    yield CONTROL, '<init>()', 'ParticleProbe.empty()'
    yield CONTROL, f'<init>(java.lang.String,{EMITTER},{RENDER},{I}Influencer[])', 'ParticleProbe.fields()'
    for name in ('name', 'emitter', 'influencers', 'renderer', 'particles', 'particleChannels', 'transform', 'scale', 'deltaTime', 'deltaTimeSqr'):
        yield CONTROL, name, 'ParticleProbe.fields()'
        yield CONTROL, name, 'ParticleProbe.empty()'
    for run in RUNS + ['init;start;now;now', 'init;start;u300;draw;end;draw']:
        for hook in ('init()', 'start()', 'end()', 'reset()', 'update(float)', 'update()', 'draw()', 'dispose()', 'copy()', 'activateParticles(int,int)', 'killParticles(int,int)', 'isComplete()', 'getBoundingBox()'):
            yield CONTROL, hook, f'ParticleProbe.run("place,size,tint,move:tangent,model",0,"{run}")'
    moves = {f'setTransform({M4})': 'set', 'setTransform(float,float,float,float,float,float,float,float)': 'set8', f'rotate({Q})': 'quat', f'rotate({V3},float)': 'axis', f'translate({V3})': 'go', f'setTranslation({V3})': 'at', 'scale(float,float,float)': 'grow', f'scale({V3})': 'growv', f'mul({M4})': 'mul', f'getTransform({M4})': 'read'}
    for sig, word in moves.items():
        for before in ('', 'set8,', 'axis,grow,', 'mul,at,quat,', 'growv,axis,go,'):
            yield CONTROL, sig, f'ParticleProbe.moved("{before}{word}")'
    for name in ('SpawnInfluencer', 'SimpleInfluencer', 'ScaleInfluencer', 'ColorInfluencer', 'Influencer', 'ModelInfluencer', 'DynamicsInfluencer'):
        for method, word in (('findInfluencer(java.lang.Class)', 'find'), ('removeInfluencer(java.lang.Class)', 'drop'), (f'replaceInfluencer(java.lang.Class,{I}Influencer)', 'swap')):
            yield CONTROL, method, f'ParticleProbe.search("{word}","{name}")'
    # Renderers and batches
    for kind, owner in enumerate((BILL, POINT, INSTANCE, CHILDREN)):
        for name in ('<init>()', 'copy()', f'isCompatible({BATCH})') + (('allocateChannels()',) if kind < 3 else ()) + (('init()', 'update()') if kind > 1 else ()):
            yield owner, name, f'ParticleProbe.renderer({kind})'
        for name in (f'setBatch({BATCH})', f'isCompatible({BATCH})', f'set({CONTROL})'):
            yield RENDER, name, f'ParticleProbe.renderer({kind})'
    yield INSTANCE, f'<init>({MODELS})', 'ParticleProbe.renderer(2)'
    for spec in ('place,model', 'place,size,model', 'place,tint,model', 'place,move:tumble,size,hue,models'):
        for run in RUNS[:2]:
            for owner, name in ((INSTANCE, 'update()'), (INSTANCE, 'init()'), (RENDER, 'update()'), (MODELS, f'draw({R}ModelInstanceControllerRenderData)'), (MODELS, 'getBufferedCount()'), (MODELS, f'getRenderables({ARR},com.badlogic.gdx.utils.Pool)'), (BATCH, f'draw({R}ParticleControllerRenderData)')):
                yield owner, name, f'ParticleProbe.drawn("{spec}","{run}")'
    for spec in ('place,child,last', 'place,children,last'):
        for name in ('update()', 'init()'):
            yield CHILDREN, name, f'ParticleProbe.drawn("{spec}","{RUNS[0]}")'
    for owner in (MODELS, BATCH):
        for name in ('begin()', 'end()', 'save(com.badlogic.gdx.assets.AssetManager,' + P + 'ResourceData)', 'load(com.badlogic.gdx.assets.AssetManager,' + P + 'ResourceData)'):
            yield owner, name, 'ParticleProbe.batch()'
    yield MODELS, '<init>()', 'ParticleProbe.batch()'
    # Effects and systems
    calls = {'init()': 'init', 'start()': 'start', 'end()': 'end', 'reset()': 'reset', 'update()': 'now', 'update(float)': 'u200', 'draw()': 'draw', 'isComplete()': 'u200', f'setTransform({M4})': 'set', f'rotate({Q})': 'quat', f'rotate({V3},float)': 'axis', f'translate({V3})': 'go', 'scale(float,float,float)': 'grow', f'scale({V3})': 'growv', 'dispose()': 'dispose', 'getBoundingBox()': 'u300', 'copy()': 'copy', f'setBatch({ARR})': 'batch', 'findController(java.lang.String)': 'find', 'getControllers()': 'init'}
    for sig, word in calls.items():
        for script in (f'init;start;u150;{word};u250', f'init;{word};start;u150;draw'):
            yield EFFECT, sig, f'ParticleProbe.effect("{script}")'
    for form, sig in enumerate(('<init>()', f'<init>({CONTROL}[])', f'<init>({EFFECT})')):
        yield EFFECT, sig, f'ParticleProbe.effects({form})'
    for sig, word in {'<init>()': '', f'add({EFFECT})': 'add', f'add({BATCH})': 'batch', f'remove({EFFECT})': 'add;add;drop', 'removeAll()': 'add;clear', 'update()': 'add;now', 'update(float)': 'add;add;u100', 'updateAndDraw()': 'add;nowdraw', 'updateAndDraw(float)': 'add;v100', 'begin()': 'batch;begin', 'end()': 'batch;end', 'draw()': 'add;u300;draw', f'getRenderables({ARR},com.badlogic.gdx.utils.Pool)': 'batch;add;v300;collect', 'getBatches()': 'batch;batch', 'get()': 'shared'}.items():
        for after in ('', ';add;v100;draw', ';batch;add;begin;v400;end;collect'):
            yield SYSTEM, sig, f'ParticleProbe.system("{word}{after}")'


def helpers(language):
    return ()


JAVA = r'''package probes;
import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.backends.headless.mock.graphics.MockGraphics;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g2d.*;
import com.badlogic.gdx.graphics.glutils.GLOnlyTextureData;
import com.badlogic.gdx.graphics.g3d.*;
import com.badlogic.gdx.graphics.g3d.attributes.*;
import com.badlogic.gdx.graphics.g3d.model.*;
import com.badlogic.gdx.graphics.g3d.particles.*;
import com.badlogic.gdx.graphics.g3d.particles.ParticleEffect;
import com.badlogic.gdx.graphics.g3d.particles.ParallelArray.*;
import com.badlogic.gdx.graphics.g3d.particles.batches.*;
import com.badlogic.gdx.graphics.g3d.particles.emitters.*;
import com.badlogic.gdx.graphics.g3d.particles.influencers.*;
import com.badlogic.gdx.graphics.g3d.particles.influencers.DynamicsModifier.*;
import com.badlogic.gdx.graphics.g3d.particles.renderers.*;
import com.badlogic.gdx.graphics.g3d.particles.values.*;
import com.badlogic.gdx.math.*;
import com.badlogic.gdx.math.collision.BoundingBox;
import com.badlogic.gdx.utils.Array;
import com.badlogic.gdx.utils.Pool;
import com.badlogic.gdx.utils.reflect.ClassReflection;
public class ParticleProbe {
    static String n(float v) { return v != v ? "n" : Float.isInfinite(v) ? "i" : "" + Math.round((double)v * 1000); }
    static String v(Vector3 v) { return n(v.x) + "," + n(v.y) + "," + n(v.z); }
    static String m(Matrix4 m) { String out = "{"; for (float value : m.val) out += n(value) + ","; return out + "}"; }
    static String box(BoundingBox b) { return "<" + v(b.min) + "/" + v(b.max) + ">"; }
    static String kind(Exception e) { String name = e.getClass().getSimpleName(); return "!" + name + (name.equals("GdxRuntimeException") ? e.getMessage() : ""); }
    static String cut(float[] data, int size) { String out = "["; for (int i = 0; i < size; i++) out += n(data[i]) + " "; return out + "]"; }
    static Model model(String id) {
        Model model = new Model(); Node node = new Node(); node.id = id;
        node.parts.add(new NodePart(new MeshPart("hull", null, 1, 3, 4), new Material("skin", ColorAttribute.createDiffuse(1, 1, 1, 1), new BlendingAttribute(0.5f))));
        model.nodes.add(node);
        return model;
    }
    static Texture texture() { TextureTrace trace = new TextureTrace(); trace.prepare(); return new Texture(new GLOnlyTextureData(24, 13, 2, 32856, 6408, 5121)); }
    static void graphics() { Gdx.graphics = new MockGraphics() { public float getDeltaTime() { return 0.125f; } }; }
    static void curve(ScaledNumericValue value, float low, float high, boolean relative) { value.setLow(low, low * 2); value.setHigh(high, high + 3); value.setRelative(relative); value.setTimeline(new float[] {0, 0.5f, 1}); value.setScaling(new float[] {0.2f, 1, 0.4f}); }
    static DynamicsModifier modifier(String word) {
        String name = word.replace("!", "");
        DynamicsModifier made = switch (name) { case "face" -> new FaceDirection(); case "spin" -> new Rotational2D(); case "pull" -> new CentripetalAcceleration(); case "brown" -> new BrownianAcceleration(); case "tumble" -> new Rotational3D(); case "polar" -> new PolarAcceleration(); default -> new TangentialAcceleration(); };
        made.isGlobal = word.endsWith("!");
        if (made instanceof Strength) curve(((Strength)made).strengthValue, 5, 9, name.equals("pull"));
        if (made instanceof Angular) { curve(((Angular)made).thetaValue, 20, 80, true); curve(((Angular)made).phiValue, 30, 140, false); }
        return made;
    }
    static ParticleController small(String name) {
        ParticleController made = new ParticleController(name, emitter(3), new ModelInstanceRenderer(new ModelInstanceParticleBatch()), part("place"), part("size"), part("model"));
        return made;
    }
    static Influencer part(String word) {
        if (word.startsWith("move:")) {
            String list = word.substring(5);
            if (list.isEmpty()) return new DynamicsInfluencer();
            String[] names = list.split("\\+"); DynamicsModifier[] mods = new DynamicsModifier[names.length];
            for (int i = 0; i < mods.length; i++) mods[i] = modifier(names[i]);
            return new DynamicsInfluencer(mods);
        }
        switch (word) {
        case "place": { RectangleSpawnShapeValue shape = new RectangleSpawnShapeValue(); shape.setActive(true); shape.setDimensions(4, 6, 8); shape.xOffsetValue.setActive(true); shape.xOffsetValue.setLow(2, 3); return new SpawnInfluencer(shape); }
        case "size": { ScaleInfluencer it = new ScaleInfluencer(); curve(it.value, 2, 5, false); return it; }
        case "tint": { ColorInfluencer.Single it = new ColorInfluencer.Single(); it.colorValue.setColors(new float[] {1, 0, 0.5f, 0, 1, 0.25f}); it.colorValue.setTimeline(new float[] {0, 1}); curve(it.alphaValue, 0.1f, 0.7f, false); return it; }
        case "hue": return new ColorInfluencer.Random();
        case "one": return new RegionInfluencer.Single(new TextureRegion(texture(), 2, 4, 15, 9));
        case "any": { RegionInfluencer.Random it = new RegionInfluencer.Random(new TextureRegion(texture(), 2, 4, 15, 9)); it.add(new TextureRegion(texture(), 0, 0, 5, 5), new TextureRegion(texture(), 6, 1, 3, 8)); return it; }
        case "film": { RegionInfluencer.Animated it = new RegionInfluencer.Animated(new TextureRegion(texture(), 2, 4, 15, 9)); it.add(new TextureRegion(texture(), 0, 0, 5, 5), new TextureRegion(texture(), 6, 1, 3, 8)); return it; }
        case "model": return new ModelInfluencer.Single(model("a"));
        case "models": return new ModelInfluencer.Random(model("a"), model("b"), model("c"));
        case "child": return new ParticleControllerInfluencer.Single(small("s"));
        case "children": return new ParticleControllerInfluencer.Random(small("s"), small("t"));
        default: return new ParticleControllerFinalizerInfluencer();
        }
    }
    static RegularEmitter emitter(int form) {
        RegularEmitter it = new RegularEmitter();
        it.setParticleCount(form == 2 ? 3 : 0, form == 3 ? 3 : form == 6 ? 0 : 7);
        it.getDuration().setLow(form == 4 ? 300 : 1500, form == 4 ? 300 : 2000);
        curve(it.getLife(), form == 1 ? 900 : 400, 800, form == 5);
        curve(it.getEmission(), form == 7 ? 0 : 12, form == 7 ? 0 : 20, form == 1);
        if (form == 1 || form == 5) { it.getDelay().setActive(true); it.getDelay().setLow(150, 250); it.getLifeOffset().setActive(true); curve(it.getLifeOffset(), 90, form == 5 ? 5000 : 120, form == 1); }
        if (form == 2) it.setContinuous(false);
        if (form == 4) it.setEmissionMode(RegularEmitter.EmissionMode.EnabledUntilCycleEnd);
        if (form == 6) it.setEmissionMode(RegularEmitter.EmissionMode.Disabled);
        return it;
    }
    static ParticleControllerRenderer<?, ?> renderer(String spec) { return spec.contains("child") ? new ParticleControllerControllerRenderer() : new ModelInstanceRenderer(new ModelInstanceParticleBatch()); }
    static ParticleController build(String spec, int form) {
        String[] words = spec.split(","); Influencer[] parts = new Influencer[words.length];
        for (int i = 0; i < parts.length; i++) parts[i] = part(words[i]);
        return new ParticleController("main", emitter(form), renderer(spec), parts);
    }
    static ChannelDescriptor[] channels() { return new ChannelDescriptor[] {ParticleChannels.Life, ParticleChannels.Position, ParticleChannels.PreviousPosition, ParticleChannels.Color, ParticleChannels.TextureRegion, ParticleChannels.Rotation2D, ParticleChannels.Rotation3D, ParticleChannels.Scale, ParticleChannels.Acceleration, ParticleChannels.AngularVelocity2D, ParticleChannels.AngularVelocity3D}; }
    static String dump(ParticleController c) {
        RegularEmitter emitter = (RegularEmitter)c.emitter;
        String out = n(emitter.percent) + (c.particles == null ? "" : c.isComplete()) + n(emitter.getPercentComplete()) + ":";
        if (c.particles == null) return out;
        int size = c.particles.size;
        out += size;
        ChannelDescriptor[] all = channels();
        for (int i = 0; i < all.length; i++) { FloatChannel channel = c.particles.getChannel(all[i]); if (channel != null) out += i + cut(channel.data, size * channel.strideSize); }
        ObjectChannel<ModelInstance> models = c.particles.getChannel(ParticleChannels.ModelInstance);
        if (models != null) for (int i = 0; i < c.particles.capacity; i++) out += models.data[i] == null ? "-" : models.data[i].nodes.first().id;
        ObjectChannel<ParticleController> children = c.particles.getChannel(ParticleChannels.ParticleController);
        if (children != null) for (int i = 0; i < c.particles.capacity; i++) out += children.data[i] == null ? "-" : children.data[i].name + children.data[i].particles.size + v(children.data[i].transform.getTranslation(new Vector3())) + v(children.data[i].scale);
        return out + box(c.getBoundingBox());
    }
    public static String run(String spec, int form, String script) {
        MathUtils.random.setSeed(77 + form);
        ParticleController c = build(spec, form);
        graphics();
        String out = "";
        for (String line : script.split(";")) {
            String[] step = line.split(" ");
            try {
                switch (step[0]) {
                case "init": c.init(); break;
                case "start": c.start(); break;
                case "end": c.end(); break;
                case "reset": c.reset(); break;
                case "now": c.update(); break;
                case "draw": c.draw(); break;
                case "dispose": c.dispose(); break;
                case "copy": c = c.copy(); break;
                case "turn": c.rotate(new Vector3(0, 0, 1), 90); c.translate(new Vector3(3, 4, 5)); c.scale(2, 2, 2); break;
                case "live": c.activateParticles(Integer.parseInt(step[1]), Integer.parseInt(step[2])); break;
                case "kill": c.killParticles(Integer.parseInt(step[1]), Integer.parseInt(step[2])); break;
                default: c.update(Float.parseFloat(step[0].substring(1)) / 1000f);
                }
                out += dump(c) + "\u007c";
            } catch (Exception e) { return out + kind(e); }
        }
        return out;
    }
    static String numbers(ScaledNumericValue value) { return n(value.getLowMin()) + n(value.getLowMax()) + n(value.getHighMin()) + n(value.getHighMax()) + value.isRelative() + value.getTimeline().length + n(value.getScale(0.25f)); }
    static String about(Influencer part) {
        if (part instanceof SpawnInfluencer) { SpawnShapeValue shape = ((SpawnInfluencer)part).spawnShapeValue; return ClassReflection.getSimpleName(shape.getClass()) + shape.isActive() + n(shape.xOffsetValue.getLowMax()); }
        if (part instanceof SimpleInfluencer) return numbers(((SimpleInfluencer)part).value);
        if (part instanceof ColorInfluencer.Single) return numbers(((ColorInfluencer.Single)part).alphaValue) + cut(((ColorInfluencer.Single)part).colorValue.getColors(), 3);
        if (part instanceof DynamicsInfluencer) { String out = ""; for (DynamicsModifier mod : ((DynamicsInfluencer)part).velocities) out += about(mod) + ";"; return out; }
        if (part instanceof DynamicsModifier) return ClassReflection.getSimpleName(part.getClass()) + ((DynamicsModifier)part).isGlobal + (part instanceof Strength ? numbers(((Strength)part).strengthValue) : "") + (part instanceof Angular ? numbers(((Angular)part).thetaValue) + numbers(((Angular)part).phiValue) : "");
        if (part instanceof RegionInfluencer) { String out = ((RegionInfluencer)part).atlasName; for (RegionInfluencer.AspectTextureRegion region : ((RegionInfluencer)part).regions) out += aspect(region); return out; }
        if (part instanceof ModelInfluencer) { String out = ""; for (Model model : ((ModelInfluencer)part).models) out += model.nodes.first().id; return out; }
        if (part instanceof ParticleControllerInfluencer) { String out = ""; for (ParticleController c : ((ParticleControllerInfluencer)part).templates) out += c == null ? "-" : c.name; return out; }
        return "none";
    }
    static Influencer fresh(String word) { return switch (word) { case "place" -> new SpawnInfluencer(); case "size" -> new ScaleInfluencer(); case "tint" -> new ColorInfluencer.Single(); case "one" -> new RegionInfluencer.Single(); case "any" -> new RegionInfluencer.Random(); case "film" -> new RegionInfluencer.Animated(); case "model" -> new ModelInfluencer.Single(); case "models" -> new ModelInfluencer.Random(); case "child" -> new ParticleControllerInfluencer.Single(); case "children" -> new ParticleControllerInfluencer.Random(); default -> part(word); }; }
    public static String part(String word, int form) {
        Influencer it = form == 0 ? fresh(word) : part(word);
        String out = ClassReflection.getSimpleName(it.getClass()) + about(it);
        if (form == 1 || form == 3) { Influencer other = (Influencer)it.copy(); return out + (other == it) + ClassReflection.getSimpleName(other.getClass()) + about(other); }
        return out;
    }
    static Influencer regionsBase(int form) { return switch (form) { case 0 -> new RegionInfluencer() { public ParticleControllerComponent copy() { return null; } }; case 1 -> new RegionInfluencer((RegionInfluencer)part("film")) { public ParticleControllerComponent copy() { return null; } }; case 2 -> new RegionInfluencer(5) { public ParticleControllerComponent copy() { return null; } };
        case 3 -> new RegionInfluencer(new TextureRegion(texture(), 0, 0, 5, 5), new TextureRegion(texture(), 6, 1, 3, 8)) { public ParticleControllerComponent copy() { return null; } }; default -> new RegionInfluencer(texture()) { public ParticleControllerComponent copy() { return null; } }; }; }
    static class PlainColor extends ColorInfluencer { public ParticleControllerComponent copy() { return null; } }
    static class PlainInfluencer extends Influencer { public ParticleControllerComponent copy() { return null; } }
    static class PlainPart extends ParticleControllerComponent { public ParticleControllerComponent copy() { return this; } }
    static class PlainSimple extends SimpleInfluencer { PlainSimple() {} PlainSimple(SimpleInfluencer it) { super(it); } public ParticleControllerComponent copy() { return null; } }
    static class PlainModifier extends DynamicsModifier { PlainModifier() {} PlainModifier(DynamicsModifier it) { super(it); } public ParticleControllerComponent copy() { return null; } }
    static class PlainStrength extends Strength { PlainStrength() {} PlainStrength(Strength it) { super(it); } public ParticleControllerComponent copy() { return null; } }
    static class PlainAngular extends Angular { PlainAngular() {} PlainAngular(Angular it) { super(it); } public ParticleControllerComponent copy() { return null; } }
    static class PlainModel extends ModelInfluencer { PlainModel() {} PlainModel(ModelInfluencer it) { super(it); } PlainModel(Model... it) { super(it); } public ParticleControllerComponent copy() { return null; } }
    static class PlainChild extends ParticleControllerInfluencer { PlainChild() {} PlainChild(ParticleControllerInfluencer it) { super(it); } PlainChild(ParticleController... it) { super(it); } public ParticleControllerComponent copy() { return null; } }
    static class PlainEmitter extends Emitter { PlainEmitter() {} PlainEmitter(Emitter it) { super(it); } public ParticleControllerComponent copy() { return null; } }
    static String facts(Influencer part) {
        if (part instanceof SimpleInfluencer) return numbers(((SimpleInfluencer)part).value);
        if (part instanceof DynamicsModifier) return ((DynamicsModifier)part).isGlobal + (part instanceof Strength ? numbers(((Strength)part).strengthValue) : "") + (part instanceof Angular ? numbers(((Angular)part).thetaValue) + numbers(((Angular)part).phiValue) : "");
        return about(part);
    }
    public static String base(String name, int form) {
        boolean copy = form == 1;
        switch (name) {
        case "ParticleControllerComponent": { PlainPart it = new PlainPart(); it.set(null); it.set(new ParticleController()); it.init(); it.allocateChannels(); it.start(); it.activateParticles(0, 2); it.update(); it.killParticles(0, 1); it.end(); it.save(null, null); it.load(null, null); it.write(null); it.read(null, null); it.dispose(); return "" + (it.copy() == it); }
        case "Emitter": { PlainEmitter it = copy ? new PlainEmitter(emitter(2)) : new PlainEmitter(); String out = it.minParticleCount + "," + it.maxParticleCount + it.isComplete(); it.percent = 1; out += it.isComplete(); it.set(emitter(3)); return out + it.minParticleCount + "," + it.maxParticleCount; }
        case "Influencer": return facts(new PlainInfluencer());
        case "ColorInfluencer": return facts(new PlainColor());
        case "SimpleInfluencer": return facts(copy ? new PlainSimple((SimpleInfluencer)part("size")) : new PlainSimple());
        case "DynamicsModifier": return facts(copy ? new PlainModifier(modifier("pull!")) : new PlainModifier());
        case "Strength": return facts(copy ? new PlainStrength((Strength)modifier("pull!")) : new PlainStrength());
        case "Angular": return facts(copy ? new PlainAngular((Angular)modifier("polar!")) : new PlainAngular());
        case "RegionInfluencer": return facts(regionsBase(form));
        case "ModelInfluencer": return facts(copy ? new PlainModel((ModelInfluencer)part("models")) : form == 2 ? new PlainModel(model("x"), model("y")) : new PlainModel());
        default: return facts(copy ? new PlainChild((ParticleControllerInfluencer)part("children")) : form == 2 ? new PlainChild(small("x"), small("y")) : new PlainChild());
        }
    }
    static String describe(RegularEmitter it) { return it.getMinParticleCount() + "," + it.getMaxParticleCount() + n(it.getDelay().getLowMin()) + it.getDelay().isActive() + n(it.getDuration().getLowMax()) + it.getDuration().isActive() + numbers(it.getLife()) + it.getLife().isActive() + numbers(it.getEmission()) + it.getEmission().isActive() + numbers(it.getLifeOffset()) + it.getLifeOffset().isActive() + it.getEmissionMode() + it.isContinuous() + (it.getDelay() == it.delayValue) + (it.getDuration() == it.durationValue) + (it.getLife() == it.lifeValue) + (it.getEmission() == it.emissionValue) + (it.getLifeOffset() == it.lifeOffsetValue); }
    public static String emission(int form) {
        RegularEmitter it = emitter(form), other = new RegularEmitter(it), last = new RegularEmitter();
        String out = describe(last) + describe(it) + describe(other);
        last.set(other); last.setMinParticleCount(2); last.setMaxParticleCount(9);
        return out + describe(last) + describe(it);
    }
    static String aspect(RegionInfluencer.AspectTextureRegion it) { return "(" + n(it.u) + "," + n(it.v) + "," + n(it.u2) + "," + n(it.v2) + "," + n(it.halfInvAspectRatio) + "," + it.imageName + ")"; }
    static TextureAtlas atlas() { TextureAtlas atlas = new TextureAtlas(); atlas.addRegion("box", texture(), 1, 2, 8, 6); return atlas; }
    public static String aspect(int form) {
        TextureRegion region = new TextureRegion(texture(), 2, 4, 15, 9);
        RegionInfluencer.AspectTextureRegion it = form == 1 ? new RegionInfluencer.AspectTextureRegion(region) : form == 2 ? new RegionInfluencer.AspectTextureRegion(new RegionInfluencer.AspectTextureRegion(atlas().findRegion("box"))) : new RegionInfluencer.AspectTextureRegion();
        String out = aspect(it);
        if (form == 3) { it.set(atlas().findRegion("box")); out += aspect(it); it.set(region); }
        if (form == 4) it.set(new RegionInfluencer.AspectTextureRegion(region));
        if (form == 5) { it.imageName = "box"; it.updateUV(atlas()); }
        if (form == 6) { it.updateUV(atlas()); out += aspect(it); it.imageName = "gone"; try { it.updateUV(atlas()); } catch (Exception e) { out += kind(e); } }
        return out + aspect(it);
    }
    public static String region(String name, int form) {
        TextureRegion region = new TextureRegion(texture(), 2, 4, 15, 9);
        RegionInfluencer it = switch (name) {
        case "Single" -> form == 1 ? new RegionInfluencer.Single(region) : form == 2 ? new RegionInfluencer.Single(texture()) : form == 3 ? new RegionInfluencer.Single(new RegionInfluencer.Single(region)) : new RegionInfluencer.Single();
        case "Random" -> form == 1 ? new RegionInfluencer.Random(region) : form == 2 ? new RegionInfluencer.Random(texture()) : form == 3 ? new RegionInfluencer.Random(new RegionInfluencer.Random(region)) : new RegionInfluencer.Random();
        default -> form == 1 ? new RegionInfluencer.Animated(region) : form == 2 ? new RegionInfluencer.Animated(texture()) : form == 3 ? new RegionInfluencer.Animated(new RegionInfluencer.Animated(region)) : new RegionInfluencer.Animated();
        };
        String out = about(it);
        if (form == 4) { it.setAtlasName("book"); it.add(region, atlas().findRegion("box")); out += about(it); it.regions.get(0).u = 0.5f; out += about(it) + about((Influencer)it.copy()); it.clear(); out += about(it) + it.regions.size; }
        return out;
    }
    public static String held(String name, int form) {
        Influencer it = name.equals("ModelInfluencer") ? (form == 0 ? new ModelInfluencer.Single() : form == 1 ? new ModelInfluencer.Random() : form == 2 ? new ModelInfluencer.Single(model("p"), model("q")) : new ModelInfluencer.Random(model("p"), model("q"), model("r")))
            : (form == 0 ? new ParticleControllerInfluencer.Single() : form == 1 ? new ParticleControllerInfluencer.Random() : form == 2 ? new ParticleControllerInfluencer.Single(small("p"), small("q")) : new ParticleControllerInfluencer.Random(small("p"), small("q"), small("r")));
        String out = about(it) + "/";
        if (it instanceof ModelInfluencer) ((ModelInfluencer)it).models.add(model("z")); else ((ParticleControllerInfluencer)it).templates.add(small("z"));
        return out + about(it) + "/" + about((Influencer)it.copy());
    }
    static String state(ParticleController c) { return c.name + (c.emitter == null) + (c.renderer == null) + c.influencers.size + (c.particles == null) + (c.particleChannels == null) + m(c.transform) + v(c.scale) + n(c.deltaTime) + n(c.deltaTimeSqr); }
    public static String empty() {
        ParticleController c = new ParticleController();
        String out = state(c);
        c.name = "n"; c.deltaTime = 0.5f; c.scale.x = 4;
        out += state(c);
        for (int i = 0; i < 4; i++) try { if (i == 0) c.init(); if (i == 1) c.start(); if (i == 2) c.draw(); if (i == 3) c.copy(); } catch (Exception e) { out += kind(e); }
        return out;
    }
    public static String fields() {
        MathUtils.random.setSeed(5);
        Emitter emitter = emitter(0); ParticleControllerRenderer<?, ?> renderer = new ModelInstanceRenderer(); Influencer a = part("place"), b = part("size");
        ParticleController c = new ParticleController("fire", emitter, renderer, a, b);
        String out = state(c) + (c.emitter == emitter) + (c.renderer == renderer) + (c.influencers.get(0) == a) + (c.influencers.get(1) == b);
        c.init(); c.update(0.25f);
        return out + state(c) + (c.particles.getChannel(ParticleChannels.Interpolation) != null) + c.particles.capacity + new ParticleController("bare", null, null).influencers.size;
    }
    static Matrix4 sample() { return new Matrix4().setToRotation(0, 0, 1, 90).translate(1, 2, 3).scale(2, 3, 4); }
    public static String moved(String script) {
        ParticleController c = new ParticleController();
        Matrix4 out = new Matrix4();
        String text = "";
        for (String word : script.split(",")) {
            switch (word) {
            case "set": c.setTransform(sample()); break;
            case "set8": c.setTransform(1, 2, 3, 0.5f, 0.5f, 0.5f, 0.5f, 2); break;
            case "quat": c.rotate(new Quaternion(0.6f, 0, 0, 0.8f)); break;
            case "axis": c.rotate(new Vector3(0, 1, 0), 30); break;
            case "go": c.translate(new Vector3(1, -2, 3)); break;
            case "at": c.setTranslation(new Vector3(7, 8, 9)); break;
            case "grow": c.scale(1.5f, 2, 3); break;
            case "growv": c.scale(new Vector3(0.5f, 4, 1)); break;
            case "mul": c.mul(sample()); break;
            default: c.getTransform(out); text += (out == c.transform) + m(out);
            }
            text += m(c.transform) + v(c.scale);
        }
        return text;
    }
    static Class kindOf(String name) { return switch (name) { case "SpawnInfluencer" -> SpawnInfluencer.class; case "SimpleInfluencer" -> SimpleInfluencer.class; case "ScaleInfluencer" -> ScaleInfluencer.class; case "ColorInfluencer" -> ColorInfluencer.class; case "Influencer" -> Influencer.class; case "ModelInfluencer" -> ModelInfluencer.class; default -> DynamicsInfluencer.class; }; }
    @SuppressWarnings("unchecked")
    public static String search(String word, String name) {
        ParticleController c = build("place,size,tint,model", 0);
        Influencer other = part("hue"), found = null;
        String out = "";
        if (word.equals("find")) found = c.findInfluencer(kindOf(name));
        if (word.equals("drop")) c.removeInfluencer(kindOf(name));
        if (word.equals("swap")) out += c.replaceInfluencer(kindOf(name), other);
        out += found == null ? "none" : "" + c.influencers.indexOf(found, true);
        for (Influencer part : c.influencers) out += ClassReflection.getSimpleName(part.getClass()) + ",";
        return out;
    }
    public static String renderer(int kind) {
        MathUtils.random.setSeed(9);
        ParticleControllerRenderer<?, ?> it = kind == 0 ? new BillboardRenderer() : kind == 1 ? new PointSpriteRenderer() : kind == 2 ? new ModelInstanceRenderer() : new ParticleControllerControllerRenderer();
        ModelInstanceParticleBatch batch = new ModelInstanceParticleBatch();
        String out = "" + it.isCompatible(batch) + it.isCompatible(null) + it.setBatch(batch);
        ParticleControllerComponent other = it.copy();
        out += (other == it) + ClassReflection.getSimpleName(other.getClass());
        ParticleController c = new ParticleController("r", emitter(3), it, part("place"), part("model"));
        try { c.init(); c.start(); c.update(0.4f); out += dump(c) + first(c); c.draw(); } catch (Exception e) { out += kind(e); }
        if (kind == 2) { ParticleController d = new ParticleController("r", emitter(3), new ModelInstanceRenderer(batch), part("place"), part("model")); d.init(); d.start(); d.update(0.4f); d.draw(); out += batch.getBufferedCount(); }
        return out;
    }
    /** The first values of every channel, which the initializers of a renderer set. */
    static String first(ParticleController c) {
        String out = "";
        for (ChannelDescriptor one : new ChannelDescriptor[] {ParticleChannels.TextureRegion, ParticleChannels.Color, ParticleChannels.Scale, ParticleChannels.Rotation2D}) { FloatChannel channel = c.particles.getChannel(one); out += channel == null ? "-" : cut(channel.data, channel.data.length); }
        return out;
    }
    static String collect(ParticleBatch<?> batch, ParticleSystem system) {
        Array<Renderable> list = new Array<>();
        Pool<Renderable> pool = new Pool<Renderable>() { protected Renderable newObject() { return new Renderable(); } };
        if (system == null) batch.getRenderables(list, pool); else system.getRenderables(list, pool);
        String out = "" + list.size;
        for (Renderable one : list) { ColorAttribute color = (ColorAttribute)one.material.get(ColorAttribute.Diffuse); BlendingAttribute blend = (BlendingAttribute)one.material.get(BlendingAttribute.Type); out += m(one.worldTransform) + n(color.color.r) + "," + n(color.color.g) + "," + n(color.color.b) + "," + n(blend.opacity); }
        return out;
    }
    public static String drawn(String spec, String script) {
        MathUtils.random.setSeed(31);
        ParticleController c = build(spec, 0);
        ModelInstanceParticleBatch batch = new ModelInstanceParticleBatch();
        String out = "" + c.renderer.setBatch(batch);
        for (String line : script.split(";")) {
            if (line.equals("init")) c.init();
            if (line.equals("start")) c.start();
            if (line.startsWith("u")) { c.update(Float.parseFloat(line.substring(1)) / 1000f); batch.begin(); c.draw(); batch.end(); out += batch.getBufferedCount() + collect(batch, null) + "|"; }
        }
        return out + dump(c);
    }
    public static String batch() {
        MathUtils.random.setSeed(3);
        ModelInstanceParticleBatch batch = new ModelInstanceParticleBatch();
        String out = "" + batch.getBufferedCount();
        ParticleController c = new ParticleController("b", emitter(0), new ModelInstanceRenderer(batch), part("place"), part("model"));
        c.init(); c.start(); c.update(0.5f); batch.begin(); c.draw(); c.draw(); batch.end(); out += batch.getBufferedCount() + collect(batch, null);
        batch.save(null, null); batch.load(null, null); batch.begin();
        try { batch.draw(null); } catch (Exception e) { out += kind(e); }
        try { collect(batch, null); } catch (Exception e) { out += kind(e); }
        batch.begin();
        return out + batch.getBufferedCount() + collect(batch, null);
    }
    static ParticleEffect pair(ModelInstanceParticleBatch batch) {
        ParticleController a = new ParticleController("a", emitter(0), new ModelInstanceRenderer(batch), part("place"), part("size"), part("model")), b = new ParticleController("b", emitter(4), new ModelInstanceRenderer(batch), part("place"), part("move:tangent"), part("model"));
        return new ParticleEffect(a, b);
    }
    static String all(ParticleEffect effect) { String out = ""; for (ParticleController c : effect.getControllers()) out += c.name + dump(c) + m(c.transform); return out; }
    public static String effect(String script) {
        MathUtils.random.setSeed(55); graphics();
        ModelInstanceParticleBatch batch = new ModelInstanceParticleBatch();
        ParticleEffect effect = pair(batch);
        String out = "";
        for (String word : script.split(";")) {
            try {
                switch (word) {
                case "init": effect.init(); break;
                case "start": effect.start(); break;
                case "end": effect.end(); break;
                case "reset": effect.reset(); break;
                case "now": effect.update(); break;
                case "draw": effect.draw(); out += batch.getBufferedCount(); break;
                case "set": effect.setTransform(sample()); break;
                case "quat": effect.rotate(new Quaternion(0.6f, 0, 0, 0.8f)); break;
                case "axis": effect.rotate(new Vector3(0, 1, 0), 30); break;
                case "go": effect.translate(new Vector3(1, -2, 3)); break;
                case "grow": effect.scale(1.5f, 2, 3); break;
                case "growv": effect.scale(new Vector3(0.5f, 4, 1)); break;
                case "dispose": effect.dispose(); break;
                case "copy": { ParticleEffect other = effect.copy(); out += other == effect; effect = other; effect.init(); effect.start(); break; }
                case "batch": { Array<ParticleBatch<?>> batches = new Array<>(); batches.add(new ModelInstanceParticleBatch()); batches.add(batch); effect.setBatch(batches); break; }
                case "find": out += effect.findController("b") == effect.getControllers().get(1); out += effect.findController("c") == null; break;
                default: effect.update(Float.parseFloat(word.substring(1)) / 1000f);
                }
                out += all(effect) + effect.isComplete() + box(effect.getBoundingBox()) + "|";
            } catch (Exception e) { return out + kind(e); }
        }
        return out;
    }
    public static String effects(int form) {
        ParticleEffect one = pair(new ModelInstanceParticleBatch()), it = form == 0 ? new ParticleEffect() : form == 1 ? new ParticleEffect(small("x"), small("y"), small("z")) : new ParticleEffect(one);
        String out = it.getControllers().size + "" + (form > 0 || it.isComplete());
        for (ParticleController c : it.getControllers()) out += c.name + c.influencers.size + (one.getControllers().contains(c, true));
        return out;
    }
    public static String system(String script) {
        MathUtils.random.setSeed(66); graphics();
        ParticleSystem system = new ParticleSystem();
        ModelInstanceParticleBatch batch = new ModelInstanceParticleBatch();
        ParticleEffect last = null;
        String out = "";
        for (String word : script.split(";")) {
            switch (word) {
            case "": break;
            case "shared": out += (ParticleSystem.get() == ParticleSystem.get()) + "" + (ParticleSystem.get() == system); break;
            case "add": last = pair(batch); last.init(); last.start(); system.add(last); break;
            case "batch": system.add(batch); break;
            case "drop": system.remove(last); system.remove(new ParticleEffect()); break;
            case "clear": system.removeAll(); break;
            case "now": system.update(); break;
            case "nowdraw": system.updateAndDraw(); break;
            case "begin": system.begin(); break;
            case "end": system.end(); break;
            case "draw": system.draw(); break;
            case "collect": out += collect(null, system); break;
            default: if (word.startsWith("v")) system.updateAndDraw(Float.parseFloat(word.substring(1)) / 1000f); else system.update(Float.parseFloat(word.substring(1)) / 1000f);
            }
            out += system.getBatches().size + "," + batch.getBufferedCount() + (last == null ? "" : all(last)) + "|";
        }
        return out;
    }
    public static String type(int kind) {
        RegionInfluencer.Single region = new RegionInfluencer.Single(); ParticleController c = small("t"); ParticleEffect effect = new ParticleEffect();
        Object[] made = {emitter(0), part("place"), part("size"), part("tint"), part("hue"), part("move:spin"), modifier("face"), modifier("spin"), modifier("pull"), modifier("brown"), modifier("tumble"), modifier("polar"), modifier("tangent"), region, part("any"), part("film"), region.regions.first(), part("model"), part("models"), part("child"), part("children"), part("last"), new BillboardRenderer(), new PointSpriteRenderer(), new ModelInstanceRenderer(), new ParticleControllerControllerRenderer(), new ModelInstanceParticleBatch(), c, effect, new ParticleSystem()};
        Class[] types = {ParticleControllerComponent.class, Emitter.class, RegularEmitter.class, Influencer.class, SimpleInfluencer.class, ScaleInfluencer.class, SpawnInfluencer.class, ColorInfluencer.class, ColorInfluencer.Random.class, ColorInfluencer.Single.class, DynamicsInfluencer.class, DynamicsModifier.class, Strength.class, Angular.class,
            FaceDirection.class, Rotational2D.class, CentripetalAcceleration.class, BrownianAcceleration.class, Rotational3D.class, PolarAcceleration.class, TangentialAcceleration.class,
            RegionInfluencer.class, RegionInfluencer.Single.class, RegionInfluencer.Random.class, RegionInfluencer.Animated.class, RegionInfluencer.AspectTextureRegion.class, ModelInfluencer.class, ModelInfluencer.Single.class, ModelInfluencer.Random.class, ParticleControllerInfluencer.class, ParticleControllerInfluencer.Single.class, ParticleControllerInfluencer.Random.class, ParticleControllerFinalizerInfluencer.class,
            ParticleControllerRenderer.class, BillboardRenderer.class, PointSpriteRenderer.class, ModelInstanceRenderer.class, ParticleControllerControllerRenderer.class, ParticleBatch.class, ModelInstanceParticleBatch.class, ParticleController.class, ParticleEffect.class, ParticleSystem.class};
        String out = ClassReflection.getSimpleName(types[kind]) + ClassReflection.isMemberClass(types[kind]) + ClassReflection.isStaticClass(types[kind]);
        for (Object value : made) out += ClassReflection.isInstance(types[kind], value) ? 1 : 0;
        return out;
    }
}
'''.replace('it.isComplete0()', 'it.isComplete()').replace(r'"\u007c"', '"|"')


TS = r'''
const {FaceDirection,Rotational2D,CentripetalAcceleration,BrownianAcceleration,Rotational3D,PolarAcceleration,TangentialAcceleration,Strength,Angular}=DynamicsModifier;
const n=(v:number):string=>v!==v ? "n" : v===Infinity || v===-Infinity ? "i" : ""+(Math.round(v*1000)+0);
const v=(p:any)=>n(p.x)+","+n(p.y)+","+n(p.z);
function m(matrix:any):string { let out="{"; for(let i=0;i<16;i++) out+=n(matrix.val[i])+","; return out+"}"; }
const box=(b:any)=>"<"+v(b.min)+"/"+v(b.max)+">";
const kind=(e:any)=>"!"+e.name+(e.name==="GdxRuntimeException" ? e.message : "");
function cut(data:any,size:number):string { let out="["; for(let i=0;i<size;i++) out+=n(data[i])+" "; return out+"]"; }
function model(id:string):any {
    const model:any=new Model(), node:any=new Node(); node.id=id;
    node.parts.add(new NodePart(new MeshPart("hull",null as any,1,3,4),new Material("skin",ColorAttribute.createDiffuse(1,1,1,1),new BlendingAttribute(0.5))));
    model.nodes.add(node);
    return model;
}
function texture():any { const trace=new TextureTrace(); trace.prepare(); return new Texture(new GLOnlyTextureData(24,13,2,32856,6408,5121)); }
function graphics() { (Gdx as any).graphics={getDeltaTime(){return 0.125;}}; }
function curve(value:any,low:number,high:number,relative:boolean) { value.setLow(low,Math.fround(low)*2); value.setHigh(high,high+3); value.setRelative(relative); value.setTimeline([0,0.5,1]); value.setScaling([Math.fround(0.2),1,Math.fround(0.4)]); }
function modifier(word:string):any {
    const name=word.replace("!","");
    const made:any=name==="face" ? new FaceDirection() : name==="spin" ? new Rotational2D() : name==="pull" ? new CentripetalAcceleration() : name==="brown" ? new BrownianAcceleration() : name==="tumble" ? new Rotational3D() : name==="polar" ? new PolarAcceleration() : new TangentialAcceleration();
    made.isGlobal=word.endsWith("!");
    if(made.strengthValue!==undefined) curve(made.strengthValue,5,9,name==="pull");
    if(made.thetaValue!==undefined) { curve(made.thetaValue,20,80,true); curve(made.phiValue,30,140,false); }
    return made;
}
function small(name:string):any { return new ParticleController(name,emitter(3),new ModelInstanceRenderer(new ModelInstanceParticleBatch()),part("place"),part("size"),part("model")); }
function part(word:string):any {
    if(word.startsWith("move:")) {
        const list=word.substring(5);
        if(list.length===0) return new DynamicsInfluencer();
        return new DynamicsInfluencer(list.split("+").map(modifier));
    }
    if(word==="place") { const shape:any=new RectangleSpawnShapeValue(); shape.setActive(true); shape.setDimensions(4,6,8); shape.xOffsetValue.setActive(true); shape.xOffsetValue.setLow(2,3); return new SpawnInfluencer(shape); }
    if(word==="size") { const it=new ScaleInfluencer(); curve(it.value,2,5,false); return it; }
    if(word==="tint") { const it=new ColorInfluencer.Single(); it.colorValue.setColors([1,0,0.5,0,1,0.25]); it.colorValue.setTimeline([0,1]); curve(it.alphaValue,0.1,0.7,false); return it; }
    if(word==="hue") return new ColorInfluencer.Random();
    if(word==="one") return new RegionInfluencer.Single(new TextureRegion(texture(),2,4,15,9));
    if(word==="any" || word==="film") { const Type:any=word==="any" ? RegionInfluencer.Random : RegionInfluencer.Animated, it:any=new Type(new TextureRegion(texture(),2,4,15,9)); it.add(new TextureRegion(texture(),0,0,5,5),new TextureRegion(texture(),6,1,3,8)); return it; }
    if(word==="model") return new ModelInfluencer.Single(model("a"));
    if(word==="models") return new ModelInfluencer.Random(model("a"),model("b"),model("c"));
    if(word==="child") return new ParticleControllerInfluencer.Single(small("s"));
    if(word==="children") return new ParticleControllerInfluencer.Random(small("s"),small("t"));
    return new ParticleControllerFinalizerInfluencer();
}
function emitter(form:number):any {
    const it=new RegularEmitter();
    it.setParticleCount(form===2 ? 3 : 0,form===3 ? 3 : form===6 ? 0 : 7);
    it.getDuration().setLow(form===4 ? 300 : 1500,form===4 ? 300 : 2000);
    curve(it.getLife(),form===1 ? 900 : 400,800,form===5);
    curve(it.getEmission(),form===7 ? 0 : 12,form===7 ? 0 : 20,form===1);
    if(form===1 || form===5) { it.getDelay().setActive(true); it.getDelay().setLow(150,250); it.getLifeOffset().setActive(true); curve(it.getLifeOffset(),90,form===5 ? 5000 : 120,form===1); }
    if(form===2) it.setContinuous(false);
    if(form===4) it.setEmissionMode(EmissionMode.EnabledUntilCycleEnd);
    if(form===6) it.setEmissionMode(EmissionMode.Disabled);
    return it;
}
const renderer=(spec:string):any=>spec.includes("child") ? new ParticleControllerControllerRenderer() : new ModelInstanceRenderer(new ModelInstanceParticleBatch());
const build=(spec:string,form:number):any=>{ const parts=spec.split(",").map(part); return new ParticleController("main",emitter(form),renderer(spec),parts); };
const channels=():any[]=>[ParticleChannels.Life,ParticleChannels.Position,ParticleChannels.PreviousPosition,ParticleChannels.Color,ParticleChannels.TextureRegion,ParticleChannels.Rotation2D,ParticleChannels.Rotation3D,ParticleChannels.Scale,ParticleChannels.Acceleration,ParticleChannels.AngularVelocity2D,ParticleChannels.AngularVelocity3D];
function dump(c:any):string {
    let out=n(c.emitter.percent)+(c.particles===null ? "" : c.isComplete())+n(c.emitter.getPercentComplete())+":";
    if(c.particles===null) return out;
    const size=c.particles.size;
    out+=size;
    const all=channels();
    for(let i=0;i<all.length;i++) { const channel=c.particles.getChannel(all[i]); if(channel!==null) out+=i+cut(channel.data,size*channel.strideSize); }
    const models=c.particles.getChannel(ParticleChannels.ModelInstance);
    if(models!==null) for(let i=0;i<c.particles.capacity;i++) out+=models.data[i]===null ? "-" : models.data[i].nodes.first().id;
    const children=c.particles.getChannel(ParticleChannels.ParticleController);
    if(children!==null) for(let i=0;i<c.particles.capacity;i++) { const child=children.data[i]; out+=child===null ? "-" : child.name+child.particles.size+v(child.transform.getTranslation(new Vector3()))+v(child.scale); }
    return out+box(c.getBoundingBox());
}
const numbers=(value:any)=>n(value.getLowMin())+n(value.getLowMax())+n(value.getHighMin())+n(value.getHighMax())+value.isRelative()+value.getTimeline().length+n(value.getScale(0.25));
const is=(type:any,value:any)=>ClassReflection.isInstance(type,value);
const named=(value:any)=>{ const name:string=value.__gdxConcreteClass; return name.substring(name.lastIndexOf(".")+1); };
const aspect=(it:any)=>"("+n(it.u)+","+n(it.v)+","+n(it.u2)+","+n(it.v2)+","+n(it.halfInvAspectRatio)+","+it.imageName+")";
const angles=(it:any)=>it.isGlobal+(is(Strength,it) ? numbers(it.strengthValue) : "")+(is(Angular,it) ? numbers(it.thetaValue)+numbers(it.phiValue) : "");
function about(it:any):string {
    let out="";
    if(is(SpawnInfluencer,it)) { const shape=it.spawnShapeValue; return named(shape)+shape.isActive()+n(shape.xOffsetValue.getLowMax()); }
    if(is(SimpleInfluencer,it)) return numbers(it.value);
    if(is(ColorInfluencer.Single,it)) return numbers(it.alphaValue)+cut(it.colorValue.getColors(),3);
    if(is(DynamicsInfluencer,it)) { for(let i=0;i<it.velocities.size;i++) out+=about(it.velocities.get(i))+";"; return out; }
    if(is(DynamicsModifier,it)) return named(it)+angles(it);
    if(is(RegionInfluencer,it)) { out+=it.atlasName; for(let i=0;i<it.regions.size;i++) out+=aspect(it.regions.get(i)); return out; }
    if(is(ModelInfluencer,it)) { for(let i=0;i<it.models.size;i++) out+=it.models.get(i).nodes.first().id; return out; }
    if(is(ParticleControllerInfluencer,it)) { for(let i=0;i<it.templates.size;i++) { const c=it.templates.get(i); out+=c===null ? "-" : c.name; } return out; }
    return "none";
}
function fresh(word:string):any {
    if(word==="place") return new SpawnInfluencer();
    if(word==="size") return new ScaleInfluencer();
    if(word==="tint") return new ColorInfluencer.Single();
    if(word==="one") return new RegionInfluencer.Single();
    if(word==="any") return new RegionInfluencer.Random();
    if(word==="film") return new RegionInfluencer.Animated();
    if(word==="model") return new ModelInfluencer.Single();
    if(word==="models") return new ModelInfluencer.Random();
    if(word==="child") return new ParticleControllerInfluencer.Single();
    if(word==="children") return new ParticleControllerInfluencer.Random();
    return part(word);
}
const facts=(it:any)=>is(DynamicsModifier,it) ? angles(it) : about(it);
const describe=(it:any)=>it.getMinParticleCount()+","+it.getMaxParticleCount()+n(it.getDelay().getLowMin())+it.getDelay().isActive()+n(it.getDuration().getLowMax())+it.getDuration().isActive()+numbers(it.getLife())+it.getLife().isActive()+numbers(it.getEmission())+it.getEmission().isActive()+numbers(it.getLifeOffset())+it.getLifeOffset().isActive()+it.getEmissionMode().toString()+it.isContinuous()+(it.getDelay()===it.delayValue)+(it.getDuration()===it.durationValue)+(it.getLife()===it.lifeValue)+(it.getEmission()===it.emissionValue)+(it.getLifeOffset()===it.lifeOffsetValue);
function atlas():any { const atlas=new TextureAtlas(); atlas.addRegion("box",texture(),1,2,8,6); return atlas; }
const state=(c:any)=>""+c.name+(c.emitter===null)+(c.renderer===null)+c.influencers.size+(c.particles===null)+(c.particleChannels===null)+m(c.transform)+v(c.scale)+n(c.deltaTime)+n(c.deltaTimeSqr);
const sample=():any=>new Matrix4().setToRotation(0,0,1,90).translate(1,2,3).scale(2,3,4);
function first(c:any):string {
    let out="";
    for(const one of [ParticleChannels.TextureRegion,ParticleChannels.Color,ParticleChannels.Scale,ParticleChannels.Rotation2D]) { const channel=c.particles.getChannel(one); out+=channel===null ? "-" : cut(channel.data,channel.data.length); }
    return out;
}
function collect(source:any):string {
    const list:any=new GdxArray(), pool={obtain(){ return new Renderable(); }};
    source.getRenderables(list,pool);
    let out=""+list.size;
    for(let i=0;i<list.size;i++) { const one=list.get(i), color=one.material.get(ColorAttribute.Diffuse), blend=one.material.get(BlendingAttribute.Type); out+=m(one.worldTransform)+n(color.color.r)+","+n(color.color.g)+","+n(color.color.b)+","+n(blend.opacity); }
    return out;
}
function pair(batch:any):any {
    const a=new ParticleController("a",emitter(0),new ModelInstanceRenderer(batch),part("place"),part("size"),part("model")), b=new ParticleController("b",emitter(4),new ModelInstanceRenderer(batch),part("place"),part("move:tangent"),part("model"));
    return new ParticleEffect(a,b);
}
function all(effect:any):string { let out=""; const list=effect.getControllers(); for(let i=0;i<list.size;i++) { const c=list.get(i); out+=c.name+dump(c)+m(c.transform); } return out; }
export class ParticleProbe {
    static run(spec:string,form:number,script:string):string {
        MathUtils.random.setSeed(77+form);
        let c=build(spec,form), out="";
        graphics();
        for(const line of script.split(";")) {
            const step=line.split(" "), name=step[0]!;
            try {
                if(name==="init") c.init();
                else if(name==="start") c.start();
                else if(name==="end") c.end();
                else if(name==="reset") c.reset();
                else if(name==="now") c.update();
                else if(name==="draw") c.draw();
                else if(name==="dispose") c.dispose();
                else if(name==="copy") c=c.copy();
                else if(name==="turn") { c.rotate(new Vector3(0,0,1),90); c.translate(new Vector3(3,4,5)); c.scale(2,2,2); }
                else if(name==="live") c.activateParticles(Number(step[1]),Number(step[2]));
                else if(name==="kill") c.killParticles(Number(step[1]),Number(step[2]));
                else c.update(Number(name.substring(1))/1000);
                out+=dump(c)+"|";
            } catch(e:any) { return out+kind(e); }
        }
        return out;
    }
    static part(word:string,form:number):string {
        const it=form===0 ? fresh(word) : part(word), out=named(it)+about(it);
        if(form===1 || form===3) { const other=it.copy(); return out+(other===it)+named(other)+about(other); }
        return out;
    }
    static base(name:string,form:number):string {
        const copy=form===1;
        if(name==="ParticleControllerComponent") { const it:any=new ParticleControllerComponent(); it.copy=()=>it; it.set(null); it.set(new ParticleController()); it.init(); it.allocateChannels(); it.start(); it.activateParticles(0,2); it.update(); it.killParticles(0,1); it.end(); it.save(null,null); it.load(null,null); it.write(null); it.read(null,null); it.dispose(); return ""+(it.copy()===it); }
        if(name==="Emitter") { const it:any=copy ? new Emitter(emitter(2)) : new Emitter(); let out=it.minParticleCount+","+it.maxParticleCount+it.isComplete(); it.percent=1; out+=it.isComplete(); it.set(emitter(3)); return out+it.minParticleCount+","+it.maxParticleCount; }
        if(name==="Influencer") return facts(new Influencer());
        if(name==="ColorInfluencer") return facts(new ColorInfluencer());
        if(name==="SimpleInfluencer") return facts(copy ? new SimpleInfluencer(part("size")) : new SimpleInfluencer());
        if(name==="DynamicsModifier") return facts(copy ? new DynamicsModifier(modifier("pull!")) : new DynamicsModifier());
        if(name==="Strength") return facts(copy ? new Strength(modifier("pull!")) : new Strength());
        if(name==="Angular") return facts(copy ? new Angular(modifier("polar!")) : new Angular());
        if(name==="RegionInfluencer") return facts(form===0 ? new RegionInfluencer() : copy ? new RegionInfluencer(part("film")) : form===2 ? new RegionInfluencer(5) : form===3 ? new RegionInfluencer(new TextureRegion(texture(),0,0,5,5),new TextureRegion(texture(),6,1,3,8)) : new RegionInfluencer(texture()));
        if(name==="ModelInfluencer") return facts(copy ? new ModelInfluencer(part("models")) : form===2 ? new ModelInfluencer(model("x"),model("y")) : new ModelInfluencer());
        return facts(copy ? new ParticleControllerInfluencer(part("children")) : form===2 ? new ParticleControllerInfluencer(small("x"),small("y")) : new ParticleControllerInfluencer());
    }
    static emission(form:number):string {
        const it=emitter(form), other=new RegularEmitter(it), last=new RegularEmitter();
        const out=describe(last)+describe(it)+describe(other);
        last.set(other); last.setMinParticleCount(2); last.setMaxParticleCount(9);
        return out+describe(last)+describe(it);
    }
    static aspect(form:number):string {
        const region=new TextureRegion(texture(),2,4,15,9), Aspect=RegionInfluencer.AspectTextureRegion;
        const it:any=form===1 ? new Aspect(region) : form===2 ? new Aspect(new Aspect(atlas().findRegion("box"))) : new Aspect();
        let out=aspect(it);
        if(form===3) { it.set(atlas().findRegion("box")); out+=aspect(it); it.set(region); }
        if(form===4) it.set(new Aspect(region));
        if(form===5) { it.imageName="box"; it.updateUV(atlas()); }
        if(form===6) { it.updateUV(atlas()); out+=aspect(it); it.imageName="gone"; try { it.updateUV(atlas()); } catch(e:any) { out+=kind(e); } }
        return out+aspect(it);
    }
    static region(name:string,form:number):string {
        const region=new TextureRegion(texture(),2,4,15,9), Type:any=name==="Single" ? RegionInfluencer.Single : name==="Random" ? RegionInfluencer.Random : RegionInfluencer.Animated;
        const it:any=form===1 ? new Type(region) : form===2 ? new Type(texture()) : form===3 ? new Type(new Type(region)) : new Type();
        let out=about(it);
        if(form===4) { it.setAtlasName("book"); it.add(region,atlas().findRegion("box")); out+=about(it); it.regions.get(0).u=0.5; out+=about(it)+about(it.copy()); it.clear(); out+=about(it)+it.regions.size; }
        return out;
    }
    static held(name:string,form:number):string {
        const models=name==="ModelInfluencer", make=models ? model : small, owner:any=models ? ModelInfluencer : ParticleControllerInfluencer, Type:any=form%2===0 ? owner.Single : owner.Random;
        const it:any=form<2 ? new Type() : form===2 ? new Type(make("p"),make("q")) : new Type(make("p"),make("q"),make("r"));
        const out=about(it)+"/";
        (models ? it.models : it.templates).add(make("z"));
        return out+about(it)+"/"+about(it.copy());
    }
    static empty():string {
        const c:any=new ParticleController();
        let out=state(c);
        c.name="n"; c.deltaTime=0.5; c.scale.x=4;
        out+=state(c);
        for(const call of ["init","start","draw","copy"]) try { c[call](); } catch(e:any) { out+=kind(e); }
        return out;
    }
    static fields():string {
        MathUtils.random.setSeed(5);
        const emit=emitter(0), draw=new ModelInstanceRenderer(), a=part("place"), b=part("size"), c:any=new ParticleController("fire",emit,draw,a,b);
        const out=state(c)+(c.emitter===emit)+(c.renderer===draw)+(c.influencers.get(0)===a)+(c.influencers.get(1)===b);
        c.init(); c.update(0.25);
        return out+state(c)+(c.particles.getChannel(ParticleChannels.Interpolation)!==null)+c.particles.capacity+new ParticleController("bare",null,null).influencers.size;
    }
    static moved(script:string):string {
        const c:any=new ParticleController(), out=new Matrix4();
        let text="";
        for(const word of script.split(",")) {
            if(word==="set") c.setTransform(sample());
            if(word==="set8") c.setTransform(1,2,3,0.5,0.5,0.5,0.5,2);
            if(word==="quat") c.rotate(new Quaternion(0.6,0,0,0.8));
            if(word==="axis") c.rotate(new Vector3(0,1,0),30);
            if(word==="go") c.translate(new Vector3(1,-2,3));
            if(word==="at") c.setTranslation(new Vector3(7,8,9));
            if(word==="grow") c.scale(1.5,2,3);
            if(word==="growv") c.scale(new Vector3(0.5,4,1));
            if(word==="mul") c.mul(sample());
            if(word==="read") { c.getTransform(out); text+=(out===c.transform)+m(out); }
            text+=m(c.transform)+v(c.scale);
        }
        return text;
    }
    static search(word:string,name:string):string {
        const c:any=build("place,size,tint,model",0), other=part("hue");
        const type:any=name==="SpawnInfluencer" ? SpawnInfluencer : name==="SimpleInfluencer" ? SimpleInfluencer : name==="ScaleInfluencer" ? ScaleInfluencer : name==="ColorInfluencer" ? ColorInfluencer : name==="Influencer" ? Influencer : name==="ModelInfluencer" ? ModelInfluencer : DynamicsInfluencer;
        let out="", found:any=null;
        if(word==="find") found=c.findInfluencer(type);
        if(word==="drop") c.removeInfluencer(type);
        if(word==="swap") out+=c.replaceInfluencer(type,other);
        out+=found===null ? "none" : ""+c.influencers.indexOf(found,true);
        for(let i=0;i<c.influencers.size;i++) out+=named(c.influencers.get(i))+",";
        return out;
    }
    static renderer(type:number):string {
        MathUtils.random.setSeed(9);
        const it:any=type===0 ? new BillboardRenderer() : type===1 ? new PointSpriteRenderer() : type===2 ? new ModelInstanceRenderer() : new ParticleControllerControllerRenderer(), batch=new ModelInstanceParticleBatch();
        let out=""+it.isCompatible(batch)+it.isCompatible(null)+it.setBatch(batch);
        const other=it.copy();
        out+=(other===it)+named(other);
        const c:any=new ParticleController("r",emitter(3),it,part("place"),part("model"));
        try { c.init(); c.start(); c.update(0.4); out+=dump(c)+first(c); c.draw(); } catch(e:any) { out+=kind(e); }
        if(type===2) { const d=new ParticleController("r",emitter(3),new ModelInstanceRenderer(batch),part("place"),part("model")); d.init(); d.start(); d.update(0.4); d.draw(); out+=batch.getBufferedCount(); }
        return out;
    }
    static drawn(spec:string,script:string):string {
        MathUtils.random.setSeed(31);
        const c=build(spec,0), batch=new ModelInstanceParticleBatch();
        let out=""+c.renderer.setBatch(batch);
        for(const line of script.split(";")) {
            if(line==="init") c.init();
            if(line==="start") c.start();
            if(line.startsWith("u")) { c.update(Number(line.substring(1))/1000); batch.begin(); c.draw(); batch.end(); out+=batch.getBufferedCount()+collect(batch)+"|"; }
        }
        return out+dump(c);
    }
    static batch():string {
        MathUtils.random.setSeed(3);
        const batch:any=new ModelInstanceParticleBatch();
        let out=""+batch.getBufferedCount();
        const c=new ParticleController("b",emitter(0),new ModelInstanceRenderer(batch),part("place"),part("model"));
        c.init(); c.start(); c.update(0.5); batch.begin(); c.draw(); c.draw(); batch.end(); out+=batch.getBufferedCount()+collect(batch);
        batch.save(null,null); batch.load(null,null); batch.begin();
        try { batch.draw(null); } catch(e:any) { out+=kind(e); }
        try { collect(batch); } catch(e:any) { out+=kind(e); }
        batch.begin();
        return out+batch.getBufferedCount()+collect(batch);
    }
    static effect(script:string):string {
        MathUtils.random.setSeed(55); graphics();
        const batch=new ModelInstanceParticleBatch();
        let effect=pair(batch), out="";
        for(const word of script.split(";")) {
            try {
                if(word==="init") effect.init();
                else if(word==="start") effect.start();
                else if(word==="end") effect.end();
                else if(word==="reset") effect.reset();
                else if(word==="now") effect.update();
                else if(word==="draw") { effect.draw(); out+=batch.getBufferedCount(); }
                else if(word==="set") effect.setTransform(sample());
                else if(word==="quat") effect.rotate(new Quaternion(0.6,0,0,0.8));
                else if(word==="axis") effect.rotate(new Vector3(0,1,0),30);
                else if(word==="go") effect.translate(new Vector3(1,-2,3));
                else if(word==="grow") effect.scale(1.5,2,3);
                else if(word==="growv") effect.scale(new Vector3(0.5,4,1));
                else if(word==="dispose") effect.dispose();
                else if(word==="copy") { const other=effect.copy(); out+=other===effect; effect=other; effect.init(); effect.start(); }
                else if(word==="batch") { const batches:any=new GdxArray(); batches.add(new ModelInstanceParticleBatch()); batches.add(batch); effect.setBatch(batches); }
                else if(word==="find") { out+=effect.findController("b")===effect.getControllers().get(1); out+=effect.findController("c")===null; }
                else effect.update(Number(word.substring(1))/1000);
                out+=all(effect)+effect.isComplete()+box(effect.getBoundingBox())+"|";
            } catch(e:any) { return out+kind(e); }
        }
        return out;
    }
    static effects(form:number):string {
        const one=pair(new ModelInstanceParticleBatch()), it:any=form===0 ? new ParticleEffect() : form===1 ? new ParticleEffect(small("x"),small("y"),small("z")) : new ParticleEffect(one);
        let out=it.getControllers().size+""+(form>0 || it.isComplete());
        for(let i=0;i<it.getControllers().size;i++) { const c=it.getControllers().get(i); out+=c.name+c.influencers.size+one.getControllers().contains(c,true); }
        return out;
    }
    static system(script:string):string {
        MathUtils.random.setSeed(66); graphics();
        const system:any=new ParticleSystem(), batch=new ModelInstanceParticleBatch();
        let last:any=null, out="";
        for(const word of script.split(";")) {
            if(word==="shared") out+=(ParticleSystem.get()===ParticleSystem.get())+""+(ParticleSystem.get()===system);
            else if(word==="add") { last=pair(batch); last.init(); last.start(); system.add(last); }
            else if(word==="batch") system.add(batch);
            else if(word==="drop") { system.remove(last); system.remove(new ParticleEffect()); }
            else if(word==="clear") system.removeAll();
            else if(word==="now") system.update();
            else if(word==="nowdraw") system.updateAndDraw();
            else if(word==="begin") system.begin();
            else if(word==="end") system.end();
            else if(word==="draw") system.draw();
            else if(word==="collect") out+=collect(system);
            else if(word.startsWith("v")) system.updateAndDraw(Number(word.substring(1))/1000);
            else if(word!=="") system.update(Number(word.substring(1))/1000);
            out+=system.getBatches().size+","+batch.getBufferedCount()+(last===null ? "" : all(last))+"|";
        }
        return out;
    }
    static type(number:number):string {
        const region=new RegionInfluencer.Single();
        const made:any[]=[emitter(0),part("place"),part("size"),part("tint"),part("hue"),part("move:spin"),modifier("face"),modifier("spin"),modifier("pull"),modifier("brown"),modifier("tumble"),modifier("polar"),modifier("tangent"),region,part("any"),part("film"),region.regions.first(),part("model"),part("models"),part("child"),part("children"),part("last"),new BillboardRenderer(),new PointSpriteRenderer(),new ModelInstanceRenderer(),new ParticleControllerControllerRenderer(),new ModelInstanceParticleBatch(),small("t"),new ParticleEffect(),new ParticleSystem()];
        const types:any[]=[ParticleControllerComponent,Emitter,RegularEmitter,Influencer,SimpleInfluencer,ScaleInfluencer,SpawnInfluencer,ColorInfluencer,ColorInfluencer.Random,ColorInfluencer.Single,DynamicsInfluencer,DynamicsModifier,Strength,Angular,
            FaceDirection,Rotational2D,CentripetalAcceleration,BrownianAcceleration,Rotational3D,PolarAcceleration,TangentialAcceleration,
            RegionInfluencer,RegionInfluencer.Single,RegionInfluencer.Random,RegionInfluencer.Animated,RegionInfluencer.AspectTextureRegion,ModelInfluencer,ModelInfluencer.Single,ModelInfluencer.Random,ParticleControllerInfluencer,ParticleControllerInfluencer.Single,ParticleControllerInfluencer.Random,ParticleControllerFinalizerInfluencer,
            ParticleControllerRenderer,BillboardRenderer,PointSpriteRenderer,ModelInstanceRenderer,ParticleControllerControllerRenderer,ParticleBatch,ModelInstanceParticleBatch,ParticleController,ParticleEffect,ParticleSystem];
        const type=types[number];
        let out=ClassReflection.getSimpleName(type)+ClassReflection.isMemberClass(type)+ClassReflection.isStaticClass(type);
        for(const value of made) out+=ClassReflection.isInstance(type,value) ? 1 : 0;
        return out;
    }
}
'''.replace('""+COMPLETE', '""+it.isComplete()')


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/ParticleProbe.java').write_text(JAVA)
    gdx = f'{ROOT}/modules/gdx'
    (directory/'particleprobe.ts').write_text(f'''import {{ParticleControllerComponent, Emitter, RegularEmitter, Influencer, SimpleInfluencer, ScaleInfluencer, SpawnInfluencer, ColorInfluencer, DynamicsInfluencer, DynamicsModifier, RegionInfluencer, ModelInfluencer, ParticleControllerInfluencer, ParticleControllerFinalizerInfluencer, ParticleControllerRenderer, BillboardRenderer, PointSpriteRenderer, ModelInstanceRenderer, ParticleControllerControllerRenderer, ParticleBatch, ModelInstanceParticleBatch, ParticleController, ParticleEffect, ParticleSystem}} from "{gdx}/particles3d.c";
import {{Array as GdxArray}} from "{gdx}/collections.c";
import {{Model, Node, NodePart, MeshPart, Material, ColorAttribute, BlendingAttribute, Renderable}} from "{gdx}/records.c";
import {{Vector3}} from "{gdx}/vector3.c";
import {{Matrix4, Quaternion, MathUtils}} from "{gdx}/math.c";
import {{Gdx, Texture, GLOnlyTextureData}} from "{gdx}/game.c";
import {{ClassReflection, ParticleChannels, EmissionMode, RectangleSpawnShapeValue, TextureRegion, TextureAtlas}} from "{gdx}/contracts.c";
import {{TextureTrace}} from "./textures.ts";
''' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ParticleProbe particleprobe.ts\n')
    return 'import probes.ParticleProbe;\n', 'import {ParticleProbe} from "./particleprobe.ts";\n'
