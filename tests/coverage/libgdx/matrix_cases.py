"""Check all nine column-major values after 2D and 3D operations."""

import re

M = 'com.badlogic.gdx.math.Matrix3'
AFFINE = 'com.badlogic.gdx.math.Affine2'
V2 = 'com.badlogic.gdx.math.Vector2'
V3 = 'com.badlogic.gdx.math.Vector3'
VALUES = 'new float[]{1,4,2,3,-1,7,-2,0,5}'
BASE = f'var a = new Matrix3({VALUES}); '


def mutations():
    yield 'idt()', 'idt()'
    yield 'set(float[])', 'set(new float[]{9,8,7,6,5,4,3,2,1,0})'
    yield f'set({M})', 'set(new Matrix3().setToTranslation(5,-6))'
    yield f'set({AFFINE})', 'set(new Affine2().setToShearing(3,4).translate(5,6))'
    for op in ('mul', 'mulLeft'):
        for rhs in ('a', 'new Matrix3().setToTranslation(-2,4)'):
            yield f'{op}({M})', f'{op}({rhs})'
    for op in ('setToTranslation', 'setToScaling', 'translate', 'trn', 'scale'):
        yield f'{op}(float,float)', f'{op}(-2,0.5f)'
        yield f'{op}({V2})', f'{op}(new Vector2(3,5))'
    yield f'trn({V3})', 'trn(new Vector3(5,-8,4))'
    yield f'scl({V3})', 'scl(new Vector3(-2,3,7))'
    yield f'scl({V2})', 'scl(new Vector2(-4,0.5f))'
    yield 'scl(float)', 'scl(-3)'
    for op in ('rotate', 'setToRotation', 'rotateRad', 'setToRotationRad'):
        for angle in ('0', '0.7f' if op.endswith('Rad') else '-42.5f'):
            yield f'{op}(float)', f'{op}({angle})'
    yield f'setToRotation({V3},float)', 'setToRotation(new Vector3(1,-2,3),67)'
    yield f'setToRotation({V3},float,float)', 'setToRotation(new Vector3(3,2,-1),0.5f,-1)'
    yield 'transpose()', 'transpose()'
    yield 'inv()', 'inv()'


def fixtures():
    for row in range(3):
        yield M, 'toString()', BASE + f'return a.toString().split("\\n")[{row}];'
    yield M, 'toString()', BASE + 'return a.toString().endsWith("\\n");'
    for i in range(9):
        key = f'M{i % 3}{i // 3}'
        yield M, key, f'return Matrix3.{key};'
        yield M, key, BASE + f'return a.val[Matrix3.{key}];'
        yield M, '<init>()', f'return new Matrix3().val[{i}];'
        yield M, f'<init>({M})', BASE + f'var b = new Matrix3(a); a.idt(); return b.val[{i}];'
        yield M, '<init>(float[])', f'var v = {VALUES}; var a = new Matrix3(v); v[{i}] = 99; return a.val[{i}];'
    yield M, 'val', BASE + 'a.val[0] = -12; return a.det();'
    yield M, 'val', BASE + 'a.val = new float[]{-1,-2,-3,-4,-5,-6,-7,-8,-9}; return a.getValues()[8];'
    yield M, 'getValues()', BASE + 'return a.getValues() == a.val;'
    yield M, 'getValues()', BASE + 'var p = a.getValues(); p[4] = 3; a.transpose(); return p[4] + a.val[1];'
    for signature, expr in mutations():
        prefix = BASE + f'var before = a.val; var result = a.{expr}; '
        yield M, signature, prefix + 'return result == a && before == a.val;'
        for i in range(9):
            yield M, signature, prefix + f'return a.val[{i}];'
    for start in (BASE, 'var a = new Matrix3(); ', 'var a = new Matrix3().setToRotation(-85).scale(2,-4); ',
                  'var a = new Matrix3().setToScaling(0,3); '):
        for name in ('det', 'getRotation', 'getRotationRad'):
            yield M, name + '()', start + f'return a.{name}();'
        for op in ('getTranslation', 'getScale'):
            prefix = start + f'var out = new Vector2(17,9); var v = a.{op}(out); '
            for value in ('v == out', 'v.x', 'v.y'):
                yield M, f'{op}({V2})', prefix + f'return {value};'
        for owner, call, axes, ctor in ((V2, 'mul', 'xy', 'new Vector2(2,-3)'),
                                        (V3, 'mul', 'xyz', 'new Vector3(2,-3,5)'),
                                        (V3, 'traMul', 'xyz', 'new Vector3(2,-3,5)')):
            prefix = start + f'var v = {ctor}; var result = v.{call}(a); '
            yield owner, f'{call}({M})', prefix + 'return result == v;'
            for axis in axes:
                yield owner, f'{call}({M})', prefix + f'return result.{axis};'
        for field in ('m00', 'm01', 'm02', 'm10', 'm11', 'm12'):
            yield AFFINE, f'set({M})', start + f'var b = new Affine2().set(a); a.idt(); return b.{field};'
    for signature, expr in [('<init>(float[])', 'new Matrix3(new float[8])'),
                            ('set(float[])', 'a.set(new float[8])'), ('inv()', 'a.inv()')]:
        yield M, signature, ('var a = new Matrix3().setToScaling(0,3); try { ' + expr + '; return -1; } '
                             'catch (Exception e) { return a.val[4]; }')


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object matrixCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=[0-9])f\b', '', body.replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)'))
            body = re.sub(r'new float\[\]\{([^}]*)\}', r'[\1]', body.replace('new float[8]', 'new Array<number>(8)'))
            yield f'function matrixCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'matrixCase{i}()'
