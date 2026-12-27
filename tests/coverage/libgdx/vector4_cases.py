"""Compare 4D vector mutations, metrics and direction tests with libGDX."""

import re

from vector_cases import parsing

V = 'com.badlogic.gdx.math.Vector4'
V3 = 'com.badlogic.gdx.math.Vector3'
V2 = 'com.badlogic.gdx.math.Vector2'
CURVE = 'com.badlogic.gdx.math.Interpolation'
F4 = 'float,float,float,float'
BASE = 'var a = new Vector4(2,-3,5,-7); '
OTHER = 'new Vector4(-4,6,1,9)'


def mutations():
    for signature, args in ((V, OTHER), (F4, '-1,2,-3,4'), ('float[]', 'new float[]{-3,2,7,8,9}'),
                            (V3 + ',float', 'new Vector3(-1,4,2),8'),
                            (V2 + ',float,float', 'new Vector2(1,-9),3,6')):
        yield f'set({signature})', f'set({args})'
    for op in ('add', 'sub', 'scl'):
        yield f'{op}({V})', f'{op}({OTHER})'
        yield f'{op}({V})', f'{op}(a)'
        yield f'{op}(float)', f'{op}(0.25f)'
        yield f'{op}({F4})', f'{op}(1,-5,3,-7)'
    yield f'mulAdd({V},float)', f'mulAdd({OTHER},0.75f)'
    yield f'mulAdd({V},{V})', f'mulAdd({OTHER},a)'
    yield f'lerp({V},float)', f'lerp({OTHER},1.25f)'
    yield f'interpolate({V},float,{CURVE})', f'interpolate({OTHER},0.25f,Interpolation.smooth)'
    yield 'setZero()', 'setZero()'
    yield 'nor()', 'nor()'
    for op in ('setLength', 'setLength2', 'limit', 'limit2'):
        for value in ('4', '100', '0'):
            yield f'{op}(float)', f'{op}({value})'
    for pair in ('1,5', '12,20', '1,20'):
        yield 'clamp(float,float)', f'clamp({pair})'


def fixtures():
    for component in 'xyzw':
        yield component, BASE + f'a.{component} = 16777217; return a.{component} - 16777216;'
    for axis in ('X', 'Y', 'Z', 'W', 'One', 'Zero'):
        yield axis, f'return Vector4.{axis} == Vector4.{axis};'
        for field in 'xyzw':
            yield axis, f'return Vector4.{axis}.{field};'
    for sig, args in [('', ''), (F4, '3,4,-2,1'), (V, 'a'), ('float[]', 'new float[]{4,-3,2,1,5}'),
                      (V2 + ',float,float', 'new Vector2(-2,-1),3,5'), (V3 + ',float', 'new Vector3(7,8,-2),-5')]:
        for field in 'xyzw':
            yield f'<init>({sig})', BASE + f'var result = new Vector4({args}); a.setZero(); return result.{field};'
    for field in 'xyzw':
        yield 'cpy()', BASE + f'var b = a.cpy(); a.setZero(); return b.{field};'
    for sig, call in (('<init>(float[])', 'new Vector4(v)'), ('set(float[])', 'a.set(v)')):
        yield sig, BASE + ('var v = new float[]{1,2,3}; try { ' + call + '; return 0; } catch (Exception e) { return a.w; }')
        yield sig, BASE + 'var v = new float[]{1,2,3,4}; var b = ' + call + '; v[3] = -5; return b.w;'
    for sig, call in mutations():
        start = BASE + f'var result = a.{call}; '
        yield sig, start + 'return result == a;'
        for field in 'xyzw':
            yield sig, start + f'return a.{field};'
    for start in (BASE, 'var a = new Vector4(); ', 'var a = new Vector4(0,0,0,1); '):
        for op in ('len', 'len2', 'hashCode', 'toString', 'isZero', 'isUnit'):
            yield op + '()', start + f'return a.{op}();'
        for op in ('isZero', 'isUnit'):
            yield op + '(float)', start + f'return a.{op}(1);'
        for call in ('nor()', 'setLength(2)', 'clamp(2,3)'):
            sig = {'nor()': 'nor()', 'setLength(2)': 'setLength(float)', 'clamp(2,3)': 'clamp(float,float)'}[call]
            yield sig, start + f'return a.{call}.w;'
    for op in ('len', 'len2'):
        yield f'{op}({F4})', f'return Vector4.{op}(2,-3,5,-7);'
    for op in ('dst', 'dst2', 'dot'):
        yield f'{op}({F4},{F4})', f'return Vector4.{op}(2,-3,5,-7,-4,6,1,9);'
        yield f'{op}({F4})', BASE + f'return a.{op}(-4,6,1,9);'
        yield f'{op}({V})', BASE + f'return a.{op}({OTHER});'
    for coords in ('2,-3,5,-7', '2,-3,5,-6.9f', '4,-6,10,-14', '-4,6,-10,14', '0,0,7,5', '0,0,0,0'):
        start = BASE + f'var b = new Vector4({coords}); '
        yield 'equals(java.lang.Object)', start + 'return a.equals(b);'
        for name in ('idt', 'hasSameDirection', 'hasOppositeDirection'):
            yield f'{name}({V})', start + f'return a.{name}(b);'
        for name in ('isOnLine', 'isCollinear', 'isCollinearOpposite', 'isPerpendicular', 'epsilonEquals'):
            yield f'{name}({V})', start + f'return a.{name}(b);'
            yield f'{name}({V},float)', start + f'return a.{name}(b,0.25f);'
        yield f'epsilonEquals({F4})', start + f'return a.epsilonEquals({coords});'
        yield f'epsilonEquals({F4},float)', start + f'return a.epsilonEquals({coords},0.25f);'
    for mask in range(16):
        coords = ','.join(str(i + 1 if mask & (1 << i) else 0) for i in range(4))
        start = f'var a = new Vector4({coords}); var b = a.cpy().scl(-2); '
        yield f'isOnLine({V})', start + 'return a.isOnLine(b);'
        yield f'isOnLine({V})', start + 'b.w += 1; return a.isOnLine(b);'
    yield 'equals(java.lang.Object)', 'return new Vector4().equals(new Vector4(0,0,0,-0.0f));'
    yield 'equals(java.lang.Object)', 'return new Vector4().equals(new Vector3());'
    yield 'hashCode()', 'return new Vector4(0,0,0,-0.0f).hashCode();'
    yield 'toString()', 'return new Vector4(-0.0f,0.1f,1e7f,-1e-4f).toString();'
    for body in parsing(4):
        yield 'fromString(java.lang.String)', 'var v = new Vector4(8,-4,6,2); ' + body


def helpers(language):
    for i, (_, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object vector4Case{i}() {{ {body} }}\n'
        else:
            body = body.replace('var ', 'const ').replace('Exception e', 'e')
            if 'fromString(' not in body:
                body = re.sub(r'(?<=[0-9])f\b', '', body)
            body = re.sub(r'new float\[\]\{([^}]*)\}', r'[\1]', body)
            yield f'function vector4Case{i}(): any {{ {body} }}\n'


def cases():
    for i, (signature, _) in enumerate(fixtures()):
        yield V, signature, f'vector4Case{i}()'
