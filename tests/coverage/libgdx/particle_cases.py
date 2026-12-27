"""Particle editor ranges, timelines, shape settings and emitter configuration."""
import re

EMITTER = 'com.badlogic.gdx.graphics.g2d.ParticleEmitter'
BASE = 'ParticleValue'
RANGE = 'RangedNumericValue'
SCALED = 'ScaledNumericValue'
INDEPENDENT = 'IndependentScaledNumericValue'
GRADIENT = 'GradientColorValue'
SHAPE = 'SpawnShapeValue'
VALUES = (BASE, 'NumericValue', RANGE, SCALED, INDEPENDENT, GRADIENT, SHAPE)
CLASSES = ('ParticleEmitter', *VALUES)
IMPORTS = [(EMITTER, 'records.c')] + [(EMITTER + '.' + name, 'records.c') for name in VALUES]
IMPORTS.extend((EMITTER + '.' + name, 'contracts.c') for name in ('SpawnShape', 'SpawnEllipseSide', 'SpriteMode'))
IMPORTS.extend([('com.badlogic.gdx.math.MathUtils', 'math.c'), ('com.badlogic.gdx.utils.Array', 'collections.c')])
CHANNELS = ('Delay', 'Duration', 'Life', 'LifeOffset', 'Emission', 'XScale', 'YScale', 'Rotation',
            'Velocity', 'Angle', 'Wind', 'Gravity', 'Transparency', 'Tint', 'XOffsetValue', 'YOffsetValue',
            'SpawnWidth', 'SpawnHeight', 'SpawnShape')
FLAGS = ('Attached', 'Continuous', 'Aligned', 'Additive', 'CleansUpBlendFunction', 'Behind', 'PremultipliedAlpha')


def owner(name):
    return EMITTER + '$' + name


def value_cases():
    for name in VALUES:
        new = f'var a = new {name}(); '
        yield owner(name), '<init>()', new + 'return a.isActive() ? 1 : 0;'
        for active in ('true', 'false'):
            for always in ('true', 'false'):
                setup = new + f'a.setActive({active}); a.setAlwaysActive({always}); '
                for flag in ('Active', 'AlwaysActive'):
                    check = f'return a.is{flag}() ? 1 : 0;'
                    yield owner(BASE), 'is' + flag + '()', setup + check
                    yield owner(BASE), 'set' + flag + '(boolean)', setup + check
        load = new + f'var b = new {name}(); b.setActive(true); a.load(b); b.setActive(false); '
        yield owner(name), f'load({owner(name)})', load + 'return a.isActive() ? 1 : 0;'
    for name, field, typ, value, suffix in [
            ('NumericValue', 'Value', 'float', '1.123456789f', ''),
            (INDEPENDENT, 'Independent', 'boolean', 'true', ' ? 1 : 0'),
            (SCALED, 'Relative', 'boolean', 'true', ' ? 1 : 0'),
            (SHAPE, 'Edges', 'boolean', 'true', ' ? 1 : 0'),
            (SHAPE, 'Shape', owner('SpawnShape'), 'SpawnShape.ellipse', '.ordinal()'),
            (SHAPE, 'Side', owner('SpawnEllipseSide'), 'SpawnEllipseSide.top', '.ordinal()')]:
        getter = ('is' if typ == 'boolean' else 'get') + field + '()'
        start = f'var a = new {name}(); '
        edit = start + f'a.set{field}({value}); '
        yield owner(name), getter, start + f'return a.{getter}{suffix};'
        yield owner(name), getter, edit + f'return a.{getter}{suffix};'
        yield owner(name), f'set{field}({typ})', edit + f'return a.{getter}{suffix};'
        yield owner(name), f'load({owner(name)})', edit + f'var b = new {name}(); b.load(a); return b.{getter}{suffix};'
    for name, field in [(RANGE, 'Low'), (SCALED, 'High')]:
        start = f'var a = new {name}(); '
        for end in ('Min', 'Max'):
            key = field + end
            edit = start + f'a.set{key}(-2.5f); '
            yield owner(name), f'get{key}()', edit + f'return a.get{key}();'
            yield owner(name), f'set{key}(float)', edit + f'return a.get{key}();'
            for args, sig in [('4.5f','float'), ('4.5f,-7','float,float')]:
                state = start + f'a.set{field}({args}); '
                yield owner(name), f'set{field}({sig})', state + f'return a.get{key}();'
                yield owner(name), 'scale(float)', state + f'a.scale(-2); return a.get{key}();'
                yield owner(name), f'load({owner(name)})', state + f'var b = new {name}(); b.load(a); a.scale(0); return b.get{key}();'
        for seed in (17, -43, 81):
            yield owner(name), f'new{field}Value()', start + f'MathUtils.random.setSeed({seed}); a.set{field}(-4,9); return a.new{field}Value();'
    for dest in (RANGE, SCALED, INDEPENDENT):
        for src in (RANGE, SCALED, INDEPENDENT):
            if VALUES.index(src) > VALUES.index(dest):
                continue
            state = f'var a = new {dest}(); var b = new {src}(); b.setActive(true); b.setLow(3,4); '
            checks = ['getLowMax()', 'isActive() ? 1 : 0']
            if src != RANGE:
                state += 'b.setHigh(5,6); b.setRelative(true); '
                checks += ['getHighMin()', 'isRelative() ? 1 : 0']
            if src == INDEPENDENT:
                state += 'b.setIndependent(true); '
                checks += ['isIndependent() ? 1 : 0']
            for check in checks:
                yield owner(dest), f'set({owner(src)})', state + f'a.set(b); b.scale(0); return a.{check};'


def curve_cases():
    for name, field, values in [(GRADIENT, 'Colors', '1,0,0,0,1,0,0,0,1'), (SCALED, 'Scaling', '-2,6,4')]:
        new = f'var a = new {name}(); '
        setup = (new + 'var times = new float[]{0,0.25f,1}; ' + f'var values = new float[]{{{values}}}; '
                 + f'a.setTimeline(times); a.set{field}(values); ')
        for key, source in [(field, 'values'), ('Timeline', 'times')]:
            yield owner(name), f'get{key}()', new + f'return a.get{key}()[0];'
            yield owner(name), f'get{key}()', setup + f'a.get{key}()[1] = 7; return {source}[1];'
            yield owner(name), f'set{key}(float[])', setup + f'{source}[1] = 9; return a.get{key}()[1];'
            for method in (['load', 'set'] if name == SCALED else ['load']):
                copy = setup + f'var b = new {name}(); b.{method}(a); {source}[1] = 8; '
                sig = f'{method}({owner(name)})'
                yield owner(name), sig, copy + f'return b.get{key}()[1];'
                yield owner(name), sig, copy + f'var old = b.get{key}(); b.{method}(a); return old == b.get{key}() ? 1 : 0;'
        for time in ('-0.5f', '0', '0.125f', '0.25f', '0.625f', '1', '3'):
            if name == SCALED:
                yield owner(name), 'getScale(float)', setup + f'return a.getScale({time});'
            else:
                for i in range(4):
                    yield owner(name), 'getColor(float)', setup + f'return a.getColor({time})[{i}];'
        method = 'getScale' if name == SCALED else 'getColor'
        yield owner(name), f'{method}(float)', new + 'a.setTimeline(new float[]{0,1}); try { a.' + method + '(1); return 0; } catch (Exception e) { return 1; }'
    yield owner(GRADIENT), 'getColor(float)', ('var a = new GradientColorValue(); var b = new GradientColorValue(); '
                                              'var first = a.getColor(0); return first == b.getColor(1) ? 1 : 0;')


def emitter_cases():
    new = 'var a = new ParticleEmitter(); '
    for key in CHANNELS:
        get = f'get{key}()'
        yield EMITTER, '<init>()', new + f'return a.{get}.isActive() ? 1 : 0;'
        yield EMITTER, get, new + f'var v = a.{get}; v.setAlwaysActive(false); v.setActive(true); return a.{get}.isActive() ? 1 : 0;'
    for key in FLAGS:
        get = ('cleansUpBlendFunction' if key == 'CleansUpBlendFunction' else 'is' + key) + '()'
        yield EMITTER, get, new + f'return a.{get} ? 1 : 0;'
        for value in ('true', 'false'):
            changed = new + f'a.set{key}({value}); '
            yield EMITTER, f'set{key}(boolean)', changed + f'return a.{get} ? 1 : 0;'
            yield EMITTER, f'<init>({EMITTER})', changed + f'return new ParticleEmitter(a).{get} ? 1 : 0;'
    settings = [('MinParticleCount','int','7',''), ('MaxParticleCount','int','13',''),
                ('Name','java.lang.String','"burn 木"',''), ('SpriteMode',owner('SpriteMode'),'SpriteMode.animated','.ordinal()')]
    for key, typ, value, suffix in settings:
        state = new + f'a.set{key}({value}); '
        check = f'return a.get{key}(){suffix};'
        yield EMITTER, f'get{key}()', state + check
        yield EMITTER, f'set{key}({typ})', state + check
        yield EMITTER, f'<init>({EMITTER})', state + f'return new ParticleEmitter(a).get{key}(){suffix};'
    yield EMITTER, 'setMaxParticleCount(int)', new + 'try { a.setMaxParticleCount(-1); return 0; } catch (Exception e) { return a.getMaxParticleCount(); }'
    for key in ('X','Y'):
        pos = new + 'a.setPosition(2.5f,-6); '
        yield EMITTER, 'setPosition(float,float)', pos + f'return a.get{key}();'
        yield EMITTER, f'get{key}()', pos + f'return new ParticleEmitter(a).get{key}();'
    yield EMITTER, 'setPosition(float,float)', new + 'a.setAttached(true); try { a.setPosition(2,4); return 0; } catch (Exception e) { return 1; }'
    paths = new + 'var paths = new Array<String>(); a.setImagePaths(paths); paths.add("a.png"); '
    yield EMITTER, 'setImagePaths(com.badlogic.gdx.utils.Array)', paths + 'return a.getImagePaths() == paths ? 1 : 0;'
    yield EMITTER, 'getImagePaths()', paths + 'return a.getImagePaths().get(0);'
    yield EMITTER, f'<init>({EMITTER})', paths + 'var b = new ParticleEmitter(a); paths.clear(); return b.getImagePaths().size;'
    for key in ('duration', 'durationTimer'):
        yield EMITTER, key, new + f'a.{key} = 7.123456789f; return a.{key};'
    for time in (-2, 3, 10, 11):
        state = new + f'a.duration = 10; a.durationTimer = {time}; '
        yield EMITTER, 'getPercentComplete()', state + 'return a.getPercentComplete();'
        yield EMITTER, 'isComplete()', state + 'return a.isComplete() ? 1 : 0;'
        yield EMITTER, 'isComplete()', state + 'a.setContinuous(true); return a.isComplete() ? 1 : 0;'
        yield EMITTER, 'allowCompletion()', state + 'a.setContinuous(true); a.allowCompletion(); return a.isComplete() ? 1 : 0;'
        yield EMITTER, 'allowCompletion()', state + 'a.allowCompletion(); return a.durationTimer;'
    for edit in ('', 'a.allowCompletion(); '):
        yield EMITTER, 'getAllowCompletion()', new + edit + 'return a.getAllowCompletion() ? 1 : 0;'
    axes = ('XScale','SpawnWidth','XOffsetValue','YScale','SpawnHeight','YOffsetValue')
    motion = ('Velocity', 'Wind', 'Gravity')
    for key in axes + motion + ('Angle','Rotation'):
        get = f'get{key}()'
        state = new + f'a.{get}.setLow(-2,5); '
        if key not in ('XOffsetValue', 'YOffsetValue'):
            state += f'a.{get}.setHigh(3,7); '
        checks = ['getLowMin()', 'getLowMax()']
        if 'Offset' not in key:
            checks += ['getHighMax()']
        for check in checks:
            yield EMITTER, 'flipY()', state + f'a.flipY(); return a.{get}.{check};'
            yield EMITTER, f'<init>({EMITTER})', state + f'var b = new ParticleEmitter(a); a.{get}.scale(0); return b.{get}.{check};'
            if key not in axes + motion:
                continue
            for method, types, args in [('scaleSize','float','2'), ('scaleSize','float,float','3,-4'), ('scaleMotion','float','-3')]:
                yield EMITTER, f'{method}({types})', state + f'a.{method}({args}); return a.{get}.{check};'
            for method in ('matchSize', 'matchXSize', 'matchYSize', 'matchMotion'):
                yield EMITTER, f'{method}({EMITTER})', state + f'var b = new ParticleEmitter(); b.{method}(a); a.{get}.scale(0); return b.{get}.{check};'


def fixtures():
    yield from value_cases()
    yield from curve_cases()
    yield from emitter_cases()


def cases():
    for i, (name, signature, _) in enumerate(fixtures()):
        yield name, signature, f'particleCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object particleCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ')
            body = re.sub(r'new float\[\]\{([^}]+)\}', r'[\1]', body)
            body = body.replace('new Array<String>()', 'new GdxArray<string>()').replace('catch (Exception e)', 'catch (e)')
            yield f'function particleCase{i}() {{ {body} }}\n'
