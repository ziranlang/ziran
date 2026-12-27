"""Compare 3D particle curves and seeded spawn coordinates with libGDX core."""
import re
from pathlib import Path

P = 'com.badlogic.gdx.graphics.g3d.particles.values.'
V = 'com.badlogic.gdx.math.Vector3'
BASE = 'ParticleValue'
RANGE = 'RangedNumericValue'
SCALED = 'ScaledNumericValue'
GRADIENT = 'GradientColorValue'
VALUES = [BASE, 'NumericValue', RANGE, SCALED, GRADIENT]
SPAWN = 'SpawnShapeValue'
PRIMITIVE = 'Primitive' + SPAWN
SHAPES = [name + SPAWN for name in ('Point', 'Line', 'Rectangle', 'Cylinder', 'Ellipse')]
TRIANGLE = 'MeshSpawnShapeValue$Triangle'
ROOT = Path(__file__).resolve().parents[3]


def curves():
    for name in VALUES:
        new = f'var a=new {name}(); '
        yield name, '<init>()', new + 'return a.isActive();'
        yield BASE, 'active', new + 'a.active=true; return a.isActive();'
        yield BASE, 'isActive()', new + 'a.setActive(true); return a.isActive();'
        yield BASE, 'setActive(boolean)', new + 'a.setActive(true); return a.active;'
        copy = new + f'a.active=true; var b=new {name}(); b.load(a); a.active=false; '
        yield name, f'load({P}{name})', copy + 'return b.active;'
    yield BASE, f'<init>({P}{BASE})', 'var a=new ParticleValue(); a.active=true; var b=new ParticleValue(a); a.active=false; return b.active;'
    name = 'NumericValue'
    assign = 'var a=new NumericValue(); a.setValue(-1.23456789f); '
    for method in ('setValue(float)', 'getValue()'):
        yield name, method, assign + 'return a.getValue();'
    yield name, f'load({P}{name})', assign + 'var b=new NumericValue(); b.load(a); a.setValue(0); return b.getValue();'
    for name, prop in [(RANGE, 'Low'), (SCALED, 'High')]:
        new = f'var a=new {name}(); '
        for tail in ['Min', 'Max']:
            key = prop + tail
            for method in [f'get{key}()', f'set{key}(float)']:
                yield name, method, new + f'a.set{key}(-7.25f); return a.get{key}();'
            for sig, args in [('float','8'), ('float,float','-5,11')]:
                setup = new + f'a.set{prop}({args}); '
                yield name, f'set{prop}({sig})', setup + f'return a.get{key}();'
                yield name, f'load({P}{name})', setup + f'var b=new {name}(); b.load(a); a.set{prop}(1); return b.get{key}();'
        for seed in [2,31,-51]:
            yield name, f'new{prop}Value()', new + f'MathUtils.random.setSeed({seed}); a.set{prop}(11,-4); return a.new{prop}Value();'
    for sig in ['isRelative()', 'setRelative(boolean)']:
        yield SCALED, sig, 'var a=new ScaledNumericValue(); a.setRelative(true); return a.isRelative();'
    for name, prop, data in [(SCALED,'Scaling','2,-2,7'),(GRADIENT,'Colors','1,0,0,0,1,0,0,0,1')]:
        setup = (f'var a=new {name}(); var times=new float[]{{0,0.25f,1}}; var data=new float[]{{{data}}}; '
                 f'a.setTimeline(times); a.set{prop}(data); ')
        yield name, 'timeline', setup + 'a.timeline=new float[]{1,2}; return a.getTimeline()[0];'
        for field, source in [('Timeline','times'),(prop,'data')]:
            yield name, f'get{field}()', setup + f'a.get{field}()[1]=9; return {source}[1];'
            yield name, f'set{field}(float[])', setup + f'{source}[1]=5; return a.get{field}()[1];'
            yield name, f'load({P}{name})', setup + f'var b=new {name}(); b.load(a); {source}[1]=9; return b.get{field}()[1];'
        for time in ['-0.25f','0','0.125f','0.25f','0.75f','1','1.5f']:
            if name == SCALED:
                yield name, 'getScale(float)', setup + f'return a.getScale({time});'
            else:
                for i in range(3):
                    yield name, 'getColor(float)', setup + f'return a.getColor({time})[{i}];'
                for i in range(5):
                    yield name, 'getColor(float,float[],int)', setup + f'var out=new float[]{{4,4,4,4,4}}; a.getColor({time},out,1); return out[{i}];'
    yield GRADIENT, 'getColor(float)', 'var a=new GradientColorValue(); var b=new GradientColorValue(); return a.getColor(0)==b.getColor(1);'
    yield GRADIENT, 'getColor(float,float[],int)', 'var a=new GradientColorValue(); var out=new float[]{4,4}; try { a.getColor(0,out,0); return -1; } catch (Exception e) { return out[1]; }'


def shapes():
    point = 'var a=new PointSpawnShapeValue(); '
    for letter, name in zip('xyz', ('Width','Height','Depth')):
        size = f'spawn{name}Value'
        offset = f'{letter}OffsetValue'
        yield SPAWN, offset, point + f'a.{offset}.setLow(3); a.{offset}.active=true; return a.spawn(new Vector3(),0).{letter};'
        yield PRIMITIVE, size, point + f'a.{size}.setHigh(4); return a.getSpawn{name}().getHighMin();'
        yield PRIMITIVE, f'getSpawn{name}()', point + f'a.getSpawn{name}().setLow(5); return a.{size}.getLowMax();'
        yield PRIMITIVE, 'setDimensions(float,float,float)', point + f'a.setDimensions(3,4,5); return a.{size}.getHighMax();'
        yield PRIMITIVE, 'setActive(boolean)', point + f'a.setActive(false); return !a.isActive() && a.{size}.active;'
        setup = point + f'a.setDimensions(3,4,5); a.{size}.setLow(2); a.{size}.setRelative(true); a.start(); '
        yield PRIMITIVE, 'start()', setup + f'return a.spawn(new Vector3(),1).{letter};'
        yield PRIMITIVE, f'load({P}{BASE})', setup + f'var b=new PointSpawnShapeValue(); b.load(a); a.setDimensions(0,0,0); return b.{size}.getHighMin();'
    for method in ['setEdges(boolean)', 'isEdges()']:
        yield PRIMITIVE, method, point + 'a.setEdges(true); return a.isEdges();'
    for name in SHAPES:
        new = f'var a=new {name}(); '
        yield name, '<init>()', new + 'return a.getSpawnWidth().getScale(1);'
        init = new + 'a.setDimensions(12,7,-9); a.setEdges(true); a.yOffsetValue.setLow(7); a.yOffsetValue.active=true; '
        seed = 'MathUtils.random.setSeed(41); '
        for method, create in [(f'<init>({P}{name})',f'new {name}(a)'),('copy()','a.copy()')]:
            copy = init + f'var b={create}; a.yOffsetValue.setLow(0); a.setDimensions(0,0,0); ' + seed
            for axis in 'xyz':
                yield name, method, copy + f'b.start(); return b.spawn(new Vector3(),1).{axis};'
        yield SPAWN, 'copy()', init + 'SpawnShapeValue source=a; var b=source.copy(); a.yOffsetValue.setLow(-9); return b.yOffsetValue.getLowMin();'
        yield SPAWN, f'load({P}{BASE})', init + f'SpawnShapeValue b=new {name}(); b.load(a); a.yOffsetValue.setLow(-9); return b.yOffsetValue.getLowMin();'
        yield SPAWN, f'spawn({V},float)', init + seed + 'a.start(); var out=new Vector3(); return a.spawn(out,1)==out;'
        for i, dims in enumerate(['12,8,6','0,8,6','12,0,6','12,8,0','-4,5,6','7,1,2']):
            setup = (new + f'MathUtils.random.setSeed({71+i}); a.setDimensions({dims}); a.setEdges({str(1<=i<=4).lower()}); '
                     'a.getSpawnHeight().setScaling(new float[]{0,1}); a.getSpawnHeight().timeline=new float[]{0,1}; '
                     'a.xOffsetValue.setLow(-3,9); a.xOffsetValue.active=true; a.start(); var out=new Vector3(41,42,43); ')
            for axis in 'xyz':
                yield name, f'spawnAux({V},float)', setup + f'a.spawnAux(out,0.5f); return out.{axis};'
                yield SPAWN, f'spawn({V},float)', setup + f'return a.spawn(out,0.5f).{axis};'
            yield name, f'spawnAux({V},float)', setup + 'a.spawnAux(out,0.5f); return MathUtils.random.nextFloat();'
            yield SPAWN, f'spawnAux({V},float)', setup + 'SpawnShapeValue s=a; s.spawnAux(out,0.5f); return out.y;'
    ellipse = 'EllipseSpawnShapeValue'
    for side in ('both', 'top', 'bottom'):
        init = f'var a=new {ellipse}(); a.setSide(SpawnSide.{side}); '
        yield ellipse, 'getSide()', init + 'return a.getSide().ordinal();'
        yield ellipse, f'setSide({P}{PRIMITIVE}$SpawnSide)', init + 'MathUtils.random.setSeed(8); a.setDimensions(4,6,8); a.start(); return a.spawn(new Vector3(),1).y;'
        yield ellipse, f'load({P}{BASE})', init + f'var b=new {ellipse}(); b.load(a); return b.getSide().ordinal();'
    coords = '1,2,3,-4,5,-6,7,8,9'
    types = ','.join(['float']*9)
    for seed in (27, -113):
        setup = f'MathUtils.random.setSeed({seed}); var out=new Vector3(); '
        for axis in 'xyz':
            yield TRIANGLE, f'<init>({types})', setup + f'var t=new Triangle({coords}); return t.pick(out).{axis};'
            yield TRIANGLE, f'pick({V})', setup + f'var t=new Triangle({coords}); t.pick(out); return t.pick(out).{axis};'
            yield TRIANGLE, f'pick({types},{V})', setup + f'return Triangle.pick({coords},out).{axis};'


def fixtures():
    yield from curves()
    yield from shapes()


def cases():
    for index, (owner, signature, _) in enumerate(fixtures()):
        yield P + owner, signature, f'Particle3D.sample{index}()'


def helpers(language):
    # The 2D ParticleEmitter nested types share names with these 3D classes.
    # Keep the same Java compilation unit for the JDK and the ZX Java compiler.
    return ''


def imports(directory):
    folder = Path(directory) / 'probes'
    folder.mkdir(exist_ok=True)
    names = [*VALUES, SPAWN, *SHAPES, PRIMITIVE+'.SpawnSide', 'MeshSpawnShapeValue.Triangle']
    java = ['package probes;\nimport com.badlogic.gdx.math.Vector3;\nimport com.badlogic.gdx.math.MathUtils;\n']
    java.extend(f'import {P}{name};\n' for name in names)
    java.append('public class Particle3D {\n')
    ts = [f'import {{ {", ".join(n.split(".")[-1] for n in names)} }} from "{ROOT}/modules/gdx/contracts.c";\n',
          f'import {{Vector3}} from "{ROOT}/modules/gdx/vector3.c";\n',
          f'import {{MathUtils}} from "{ROOT}/modules/gdx/math.c";\n', 'export class Particle3D {\n']
    for index, (_, _, body) in enumerate(fixtures()):
        java.append(f'public static Object sample{index}() {{ {body} }}\n')
        body = re.sub(r'(?<=\d)f\b','',body).replace('var ', 'const ').replace('SpawnShapeValue ', 'const ')
        body = re.sub(r'new float\[\]\{([^}]*)\}',r'[\1]',body).replace('catch (Exception e)', 'catch (e)')
        ts.append(f'static sample{index}() {{ {body} }}\n')
    (folder/'Particle3D.java').write_text(''.join(java)+'}\n')
    (folder/'Particle3D.ts').write_text(''.join(ts)+'}\n')
    return 'import probes.Particle3D;\n', 'import {Particle3D} from "./probes/Particle3D.ts";\n'
