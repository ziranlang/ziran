"""Exercise affine compositions against the libGDX core JAR."""

import re

AFFINE = 'com.badlogic.gdx.math.Affine2'
VECTOR = 'com.badlogic.gdx.math.Vector2'
FIELDS = ('m00', 'm01', 'm02', 'm10', 'm11', 'm12')
BASE = 'var a = new Affine2().setToTrnScl(5,-9,2,-4).shear(0.5f,-1); '
SECOND = 'var b = new Affine2().setToShearing(-2,3).translate(4,-7); '


def mutations():
    yield 'idt()', 'idt()'
    yield f'set({AFFINE})', 'set(b)'
    yield f'setToProduct({AFFINE},{AFFINE})', 'setToProduct(b,new Affine2().setToTranslation(3,5))'
    for left, right in (('a', 'b'), ('b', 'a'), ('a', 'a')):
        yield f'setToProduct({AFFINE},{AFFINE})', f'setToProduct({left},{right})'
    for method in ('mul', 'preMul'):
        for other in ('a', 'b'):
            yield f'{method}({AFFINE})', f'{method}({other})'
    for method in ('setToTranslation', 'setToScaling', 'setToShearing', 'translate', 'preTranslate',
                   'scale', 'preScale', 'shear', 'preShear'):
        yield f'{method}(float,float)', f'{method}(-3,0.25f)'
        yield f'{method}({VECTOR})', f'{method}(new Vector2(4,-2))'
    for method in ('setToRotation', 'rotate', 'preRotate', 'setToRotationRad', 'rotateRad', 'preRotateRad'):
        for angle in ('0', '-1.2f' if method.endswith('Rad') else '-30.25f', '1.57f' if method.endswith('Rad') else '90'):
            yield f'{method}(float)', f'{method}({angle})'
    yield 'setToRotation(float,float)', 'setToRotation(-2,3)'
    for method in ('setToTrnRotScl', 'setToTrnRotRadScl'):
        for angle in ('0', '0.75f' if 'Rad' in method else '23.5f'):
            yield f'{method}(float,float,float,float,float)', f'{method}(7,-8,{angle},2,-3)'
            yield f'{method}({VECTOR},float,{VECTOR})', f'{method}(new Vector2(-3,2),{angle},new Vector2(4,5))'
    yield 'setToTrnScl(float,float,float,float)', 'setToTrnScl(1,-5,4,0)'
    yield f'setToTrnScl({VECTOR},{VECTOR})', 'setToTrnScl(new Vector2(2,3),new Vector2(4,5))'
    yield 'inv()', 'inv()'


def fixtures():
    for row in range(3):
        yield 'toString()', BASE + f'return a.toString().split("\\n")[{row}];'
    yield 'toString()', BASE + 'return a.toString().endsWith("\\n");'
    for field in FIELDS:
        yield '<init>()', f'return new Affine2().{field};'
        yield f'<init>({AFFINE})', BASE + f'var copy = new Affine2(a); a.idt(); return copy.{field};'
        yield field, BASE + f'a.{field} = 16777217; return a.{field} - 16777216;'
    for signature, call in mutations():
        prefix = BASE + (SECOND if 'b' in call else '') + f'var result = a.{call}; '
        yield signature, prefix + 'return a == result;'
        for field in FIELDS:
            yield signature, prefix + f'return a.{field};'
    for start in ('var a = new Affine2(); ', 'var a = new Affine2().setToTranslation(-3,7); ',
                  'var a = new Affine2().setToScaling(1,0); ', BASE, BASE + 'a.inv(); '):
        for name in ('isIdt', 'isTranslation', 'det'):
            yield name + '()', start + f'return a.{name}();'
        start += 'var v = new Vector2(3,5); '
        yield f'getTranslation({VECTOR})', start + 'return a.getTranslation(v) == v;'
        for axis in 'xy':
            yield f'getTranslation({VECTOR})', start + f'a.getTranslation(v); return v.{axis};'
            yield f'applyTo({VECTOR})', start + f'a.applyTo(v); return v.{axis};'
    yield 'inv()', ('var a = new Affine2().setToShearing(2,0.5f); try { a.inv(); return false; } '
                    'catch (Exception e) { return a.m01 == 2 && a.m10 == 0.5f; }')


def helpers(language):
    for i, (_, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object affineCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=[0-9])f\b', '', body.replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)'))
            yield f'function affineCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (signature, _) in enumerate(fixtures()):
        yield AFFINE, signature, f'affineCase{i}()'
