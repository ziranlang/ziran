"""Environment lighting, vector ownership and directional accumulation."""
import re

ENV = 'com.badlogic.gdx.graphics.g3d.environment.'
COLOR = 'com.badlogic.gdx.graphics.Color'
VECTOR = 'com.badlogic.gdx.math.Vector3'
CUBE = ENV + 'AmbientCubemap'
HARMONICS = ENV + 'SphericalHarmonics'
LIGHTS = ('PointLight', 'DirectionalLight', 'SpotLight')
CLASSES = LIGHTS + ('AmbientCubemap', 'SphericalHarmonics')
IMPORTS = [(ENV + name, 'vector3.c') for name in CLASSES]
IMPORTS.extend([(COLOR, 'color.c'), (VECTOR, 'vector3.c')])


def lighting(name):
    owner = ENV + name
    setup = f'var a = new {name}(); '
    vectors = (['Position'] if name != 'DirectionalLight' else []) + (['Direction'] if name != 'PointLight' else [])
    scalars = ([] if name == 'DirectionalLight' else ['Intensity']) + (['CutoffAngle', 'Exponent'] if name == 'SpotLight' else [])
    yield owner, '<init>()', setup + 'return a.color.toString();'
    yield ENV + 'BaseLight', 'color', setup + 'var c = a.color; c.set(1,0.5f,0,1); return a.color.g;'
    yield ENV + 'BaseLight', 'setColor(float,float,float,float)', setup + 'return a.setColor(-1,0.25f,2,0.9f).color.toString();'
    yield ENV + 'BaseLight', f'setColor({COLOR})', setup + 'var c = new Color(1,0.5f,0,1); a.setColor(c); c.g = 1; return a.color.g;'
    for title in vectors:
        field = title.lower()
        yield owner, field, setup + f'a.{field}.set(1,2,3); return a.{field}.len2();'
        yield owner, f'set{title}(float,float,float)', setup + f'var v = a.{field}; return a.set{title}(3,4,5).{field} == v ? v.y : 0;'
        yield owner, f'set{title}({VECTOR})', setup + f'var v = new Vector3(2,4,6); a.set{title}(v); v.y = 0; return a.{field}.y;'
    for key in scalars:
        field = key[0].lower() + key[1:]
        yield owner, field, setup + f'a.{field} = 1.123456789f; return a.{field};'
        yield owner, f'set{key}(float)', setup + f'return a.set{key}(-3.25f).{field};'
    color = 'new Color(0.5f,0.25f,0.75f,0.9f)'
    xyz = ['1,2,3' if v == 'Position' else '0,-3,4' for v in vectors]
    checks = ['color.g', 'color.a'] + [v.lower() + '.y' for v in vectors] + [key[0].lower() + key[1:] for key in scalars]
    for rgb, rgbtypes in [([color], [COLOR]), (['0.1f','0.2f','0.3f'], ['float'] * 3)]:
        for args, types in [(['new Vector3(' + v + ')' for v in xyz], [VECTOR] * len(vectors)), (xyz, ['float'] * 3 * len(vectors))]:
            signature = 'set(' + ','.join(rgbtypes + types + ['float'] * len(scalars)) + ')'
            state = setup + 'a.set(' + ','.join(rgb + args + ['2','30','4'][:len(scalars)]) + '); '
            for key in checks:
                yield owner, signature, state + f'return a.{key};'
    state = setup + 'a.set(' + ','.join(['0.1f', '0.2f', '0.3f'] + xyz + ['2', '30', '4'][:len(scalars)]) + '); '
    clone = state + f'var b = new {name}(); b.set(a); '
    for key in checks:
        yield owner, f'set({owner})', clone + f'a.{key} = 0; return b.{key};'
    for cast, signature in [('', owner), ('(Object)', 'java.lang.Object')]:
        for edit in ('', 'b.color.a = 0; ', f'b.{vectors[0].lower()}.x = -1; '):
            yield owner, f'equals({signature})', clone + edit + f'return a.equals({cast}b) ? 1 : 0;'
    mismatch = 'PointLight' if name == 'DirectionalLight' else 'DirectionalLight'
    yield owner, 'equals(java.lang.Object)', state + f'return a.equals(new {mismatch}()) ? 1 : 0;'
    null_args = ['null'] * (1 + len(vectors)) + ['8','45','6'][:len(scalars)]
    null_sig = [COLOR] + [VECTOR] * len(vectors) + ['float'] * len(scalars)
    for key in checks:
        yield owner, 'set(' + ','.join(null_sig) + ')', state + f'a.set({",".join(null_args)}); return a.{key};'
    if scalars:
        for delta in ['0.0000005f', '0.00005f']:
            yield owner, f'equals({owner})', clone + f'b.intensity += {delta}; return a.equals(b) ? 1 : 0;'
    if name == 'SpotLight':
        for target in ('1,2,3', '1,5,7', '0,0,0'):
            yield owner, f'setTarget({VECTOR})', state + f'return a.setTarget(new Vector3({target})).direction.y;'


def ambient_cases():
    color = 'new Color(0.25f,0.5f,0.75f,1)'
    for owner, name, size in [(CUBE, 'AmbientCubemap', 18), (HARMONICS, 'SphericalHarmonics', 27)]:
        setup = f'var a = new {name}(); '
        yield owner, '<init>()', setup + 'return a.data.length;'
        yield owner, 'data', setup + 'a.data[7] = 3; return a.data[7];'
        array = f'var values = new float[{size}]; values[4] = 3.5f; '
        yield owner, '<init>(float[])', array + f'var a = new {name}(values); values[4] = 42; return a.data[4];'
        yield owner, '<init>(float[])', f'try {{ new {name}(new float[17]); return 0; }} catch (Exception e) {{ return 1; }}'
        yield owner, 'set(float[])', setup + array + 'a.set(values); values[4] = 42; return a.data[4];'
        for key in (0, 4, size-1):
            yield owner, f'set({COLOR})', setup + f'return a.set({color}).data[{key}];'
            yield owner, 'set(float,float,float)', setup + f'return a.set(1,-2,3).data[{key}];'
        # A cubemap contains 18 values. Upstream copies that prefix before
        # raising on the nineteenth element of a 27-element harmonic array.
        yield owner, f'set({CUBE})', (setup + 'var b = new AmbientCubemap().set(2,3,4); '
                                     'try { a.set(b); b.clear(); return a.data[17]; } catch (Exception e) { return -a.data[17]; }')
    new = 'var a = new AmbientCubemap(); '
    start = new + 'a.set(1,2,3); '
    yield CUBE, f'<init>({CUBE})', start + 'var b = new AmbientCubemap(a); a.clear(); return b.data[17];'
    yield CUBE, 'clear()', start + 'return a.clear().data[7];'
    text = r'1.0, 2.0, 3.0\n' * 6
    yield CUBE, 'toString()', start + f'String result = a.toString(); return result.equals("{text}") ? 1 : 0;'
    for i in range(3):
        yield CUBE, 'clamp()', new + f'return a.set(-3,0.25f,2).clamp().data[{i}];'
    for side in (0, 3, 5, -1, 6):
        yield CUBE, f'getColor({COLOR},int)', (new + f'var out = new Color(); try {{ a.data[9] = 0.25f; return a.getColor(out,{side}) == out ? out.r : -1; }} '
                                             'catch (Exception e) { return -2; }')
    point = 'new Vector3(1,2,3)'
    target = 'new Vector3(-1,5,2)'
    for sig, args in [('float,float,float', '0.25f,0.5f,0.75f'), (COLOR, color)]:
        choices = [(sig, args), (sig + ',' + VECTOR, args + ',' + target),
                   (sig + ',float,float,float', args + ',-1,5,2'), (sig + ',float,float,float', args + ',0,0,0')]
        if sig == COLOR:
            choices += [(f'{sig},{VECTOR},{VECTOR}', f'{args},{point},{target}'),
                        (f'{sig},{VECTOR},{VECTOR},float', f'{args},{point},{target},3.5f')]
        for signature, values in choices:
            for index in (0, 3, 7, 10, 14, 17):
                yield CUBE, f'add({signature})', start + f'return a.add({values}).data[{index}];'


def fixtures():
    for name in LIGHTS:
        yield from lighting(name)
    yield from ambient_cases()


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'lightCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object lightCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ').replace('(Object)', '')
            body = body.replace('catch (Exception e)', 'catch (e)')
            body = re.sub(r'String result = a.toString\(\); return result.equals\((".*")\)', r'return a.toString() === \1', body)
            body = re.sub(r'new float\[(\d+)\]', r'new Array(\1).fill(0)', body)
            yield f'function lightCase{i}() {{ {body} }}\n'
