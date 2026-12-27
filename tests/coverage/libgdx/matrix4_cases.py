"""Exercise Matrix4 storage, affine conversions and 3D transformations."""

import re

M = 'com.badlogic.gdx.math.Matrix4'
M3 = 'com.badlogic.gdx.math.Matrix3'
A = 'com.badlogic.gdx.math.Affine2'
V = 'com.badlogic.gdx.math.Vector3'
Q = 'com.badlogic.gdx.math.Quaternion'
RAY = 'com.badlogic.gdx.math.collision.Ray'
BOX = 'com.badlogic.gdx.math.collision.BoundingBox'
VALUES = 'new float[]{1,-2,3,4,5,-6,7,8,-9,10,11,-12,13,14,-15,16}'
BASE = f'var a = new Matrix4({VALUES}); '
AFFINE = 'new Affine2().setToShearing(2,-3).translate(4,5)'


def changes():
    f3 = 'float,float,float'
    f4 = f3 + ',float'
    f6 = f3 + ',' + f3
    for method in ('translate', 'scl', 'scale'):
        yield f'{method}({f3})', f'{method}(-2,3,0.5f)'
        if method != 'scale':
            yield f'{method}({V})', f'{method}(new Vector3(-2,3,0.5f))'
    pos, direction, up = 'new Vector3(2,5,3)', 'new Vector3(-3,1,7)', 'new Vector3(0,1,2)'
    for op in ('setToLookAt', 'rotateTowardDirection', 'rotateTowardTarget'):
        yield f'{op}({V},{V})', f'{op}({direction},{up})'
    yield f'setToLookAt({V},{V})', f'setToLookAt(new Vector3(),{up})'
    for op in ('setToLookAt', 'setToWorld'):
        yield f'{op}({V},{V},{V})', f'{op}({pos},{direction},{up})'
    first = 'new Matrix4().setToRotation(1,2,3,35).setTranslation(4,5,6)'
    second = 'new Matrix4().setToTranslationAndScaling(-7,2,3,1,2,3)'
    items = f'new Matrix4[]{{{first},{second},new Matrix4().setToRotation(1,0,0,-30)}}'
    yield f'avg({M},float)', f'avg({first},0.25f)'
    yield f'avg({M},float)', 'avg(a,0.5f)'
    yield f'avg({M}[])', f'avg({items})'
    yield f'avg({M}[],float[])', f'avg({items},new float[]{{0.3f,0.1f,0.6f}})'
    for op in ('mul', 'mulLeft'):
        yield f'{op}({M})', f'{op}({second})'
        yield f'{op}({M})', f'{op}(a)'
    yield 'inv()', 'inv()'
    yield 'toNormalMatrix()', 'toNormalMatrix()'
    yield 'scl(float)', 'scl(-1.5f)'
    yield f'lerp({M},float)', 'lerp(new Matrix4().setToTranslation(5,7,9),1.5f)'
    yield f'lerp({M},float)', 'lerp(a,0.25f)'
    yield f'setToOrtho2D({f4})', 'setToOrtho2D(4,-7,9,14)'
    yield f'setToProjection({f4})', 'setToProjection(1,500,60,1.25f)'
    for op in ('setToOrtho', 'setToOrtho2D', 'setToProjection'):
        yield f'{op}({f6})', f'{op}(-5,2,-6,3,1,300)'
    yield f'rotate({Q})', 'rotate(new Quaternion(0.5f,-0.5f,0.5f,0.5f))'
    yield f'setToRotation({f6})', 'setToRotation(1,0,0,0,1,0)'
    for suffix in ('', 'Rad'):
        yield f'setFromEulerAngles{suffix}({f3})', f'setFromEulerAngles{suffix}(2,-7,25)'
        for name in ('setToRotation', 'rotate'):
            op = name + suffix
            yield f'{op}({V},float)', f'{op}(new Vector3(1,2,-3),-25)'
            yield f'{op}({f4})', f'{op}(3,-7,10,1.25f)'
            yield f'{op}({f4})', f'{op}(3,7,10,0)'
            if not suffix:
                yield f'{op}({V},{V})', f'{op}(new Vector3(0,1,0),new Vector3(0,0,1))'
    yield 'idt()', 'idt()'
    yield 'tra()', 'tra()'
    yield 'set(float[])', 'set(new float[]{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17})'
    yield f'set({M3})', 'set(new Matrix3(new float[]{2,3,4,-5,6,7,8,9,-10}))'
    yield f'set({V},{V},{V},{V})', ('set(new Vector3(1,2,3),new Vector3(4,5,6),'
                                     'new Vector3(7,8,9),new Vector3(-1,-2,-3))')
    for op in ('set', 'setAsAffine'):
        yield f'{op}({A})', f'{op}({AFFINE})'
        yield f'{op}({M})', f'{op}(new Matrix4().setToTranslationAndScaling(4,5,6,7,-8,9))'
        yield f'{op}({M})', f'{op}(a)'
    for op in ('setToTranslation', 'setTranslation', 'trn', 'setToScaling'):
        yield f'{op}({V})', f'{op}(new Vector3(-5,0.5f,7))'
        yield f'{op}(float,float,float)', f'{op}(-3,0,4)'
    yield f'setToTranslationAndScaling({V},{V})', ('setToTranslationAndScaling('
                                                   'new Vector3(-1,2,3),new Vector3(4,0,-6))')
    yield 'setToTranslationAndScaling(float,float,float,float,float,float)', 'setToTranslationAndScaling(2,-1,4,5,-2,3)'


def algebra():
    for start in (BASE, 'var a = new Matrix4().setToRotation(1,-2,3,45).translate(2,3,-4).scale(2,4,-3); ',
                  'var a = new Matrix4().setToProjection(1,100,65,1.6f); '):
        yield M, 'det()', start + 'return a.det();'
        yield M, 'det(float[])', start + 'return Matrix4.det(a.val);'
        yield M, 'inv(float[])', start + 'return Matrix4.inv(a.val);'
        for i in range(16):
            yield M, 'inv(float[])', start + f'Matrix4.inv(a.val); return a.val[{i}];'
            yield M, 'inv()', start + f'return a.inv().val[{i}];'
    for operand in ('a.val', 'new Matrix4().setToTranslationAndScaling(2,-5,1,7,-3,4).val'):
        for i in range(16):
            yield M, 'mul(float[],float[])', BASE + f'Matrix4.mul(a.val,{operand}); return a.val[{i}];'
    singular = 'var a = new Matrix4().setToTranslationAndScaling(3,4,5,1,0,-2); '
    yield M, 'inv(float[])', singular + 'return Matrix4.inv(a.val);'
    for i in range(16):
        yield M, 'inv(float[])', singular + f'Matrix4.inv(a.val); return a.val[{i}];'
        for op in ('inv()', 'toNormalMatrix()'):
            yield M, op, singular + f'try {{ a.{op}; return -99; }} catch (Exception e) {{ return a.val[{i}]; }}'
    for signature, expr in [('det(float[])', 'Matrix4.det(v)'), ('inv(float[])', 'Matrix4.inv(v)'),
                            ('mul(float[],float[])', 'Matrix4.mul(a.val,v)')]:
        yield M, signature, BASE + f'var v = new float[15]; try {{ {expr}; return -1; }} catch (Exception e) {{ return a.val[0]; }}'


def fixtures():
    yield from algebra()
    for i in range(4):
        yield M, 'toString()', BASE + f'return a.toString().split("\\n")[{i}];'
    yield M, 'toString()', BASE + 'return a.toString().endsWith("\\n");'
    for signature, expr in [(f'avg({M}[])', 'Matrix4[] empty = new Matrix4[0]; a.avg(empty)'),
                            (f'avg({M}[],float[])', 'float[] weights = new float[0]; a.avg(new Matrix4[]{a},weights)')]:
        yield M, signature, BASE + f'try {{ {expr}; return 0; }} catch (Exception e) {{ return a.val[2]; }}'
    for op in ('mulVec', 'prj', 'rot'):
        for args in ('', ',1,2,5', ',0,3,3', ',2,0,4'):
            sig = f'{op}(float[],float[]' + (',int,int,int)' if args else ')')
            start = BASE + 'var v = new float[]{3,-2,5,7,-9,-4,2,1,3,8}; '
            for i in range(10):
                yield M, sig, start + f'Matrix4.{op}(a.val,v{args}); return v[{i}];'
        # Only Java's single-vector operations bounds-check their arguments.
        yield M, f'{op}(float[],float[])', BASE + ('var v = new float[]{3,-2}; try { '
            f'Matrix4.{op}(a.val,v); return 0; }} catch (Exception e) {{ return v[0]; }}')
    for i in range(16):
        key = f'M{i % 4}{i // 4}'
        yield M, key, BASE + f'return a.val[Matrix4.{key}];'
        yield M, '<init>()', f'return new Matrix4().val[{i}];'
        yield M, '<init>(float[])', f'var v = {VALUES}; var a = new Matrix4(v); v[{i}] = 99; return a.val[{i}];'
        for signature, expr in [(f'<init>({M})', 'new Matrix4(a)'), ('cpy()', 'a.cpy()')]:
            yield M, signature, BASE + f'var b = {expr}; a.idt(); return b.val[{i}];'
    yield M, 'val', BASE + 'a.val[13] = 17; return a.getTranslation(new Vector3()).y;'
    yield M, 'getValues()', BASE + 'return a.getValues() == a.val;'
    yield M, 'getValues()', BASE + 'var v = a.getValues(); v[2] = -9; a.tra(); return v[8];'
    for signature, expr in changes():
        start = BASE + f'var values = a.val; var result = a.{expr}; '
        yield M, signature, start + 'return result == a && values == a.val;'
        for i in range(16):
            yield M, signature, start + f'return a.val[{i}];'
    for i in range(9):
        yield M3, f'set({M})', BASE + f'var b = new Matrix3().set(a); a.idt(); return b.val[{i}];'
    for field in ('m00', 'm01', 'm02', 'm10', 'm11', 'm12'):
        yield A, f'set({M})', BASE + f'var b = new Affine2().set(a); a.idt(); return b.{field};'
    for value in ('out == result', 'result.x', 'result.y', 'result.z'):
        yield M, f'getTranslation({V})', BASE + 'var out = new Vector3(); var result = a.getTranslation(out); return ' + value + ';'
    for i in range(13):
        yield M, 'extract4x3Matrix(float[])', BASE + f'var dst = {VALUES}; a.extract4x3Matrix(dst); return dst[{i}];'
    for size in (0, 7, 11):
        yield M, 'extract4x3Matrix(float[])', BASE + (f'var dst = new float[{size}]; try {{ a.extract4x3Matrix(dst); return -1; }} '
                                                     'catch (Exception e) { return dst.length; }')
    for expr in ('new Matrix4(new float[15])', 'a.set(new float[15])'):
        signature = 'set(float[])' if expr.startswith('a.') else '<init>(float[])'
        yield M, signature, BASE + f'try {{ {expr}; return -1; }} catch (Exception e) {{ return a.val[5]; }}'
    for edit in ('', 'a.setToTranslation(1,2,3);', 'a.val[4] = 0.0000005f;', 'a.val[4] = -0.000002f;',
                 'a.val[15] = 0;', 'a.val[10] = -1;', 'a.val[3] = 5;'):
        yield M, 'hasRotationOrScaling()', f'var a = new Matrix4(); {edit} return a.hasRotationOrScaling();'


    for start in (BASE, 'var a = new Matrix4().setToTranslationAndScaling(4,-5,6,2,-3,0.5f); ',
                  'var a = new Matrix4().setToScaling(0,0,0); '):
        yield M, 'det3x3()', start + 'return a.det3x3();'
        for axis in 'XYZ':
            for suffix in ('', 'Squared'):
                op = f'getScale{axis}{suffix}()'
                yield M, op, start + f'return a.{op};'
        for value in ('result == v', 'v.x', 'v.y', 'v.z'):
            yield M, f'getScale({V})', start + f'var v = new Vector3(); var result = a.getScale(v); return {value};'
        for op in ('mul', 'traMul', 'prj', 'rot', 'unrotate', 'untransform', 'mul4x3'):
            packed = op == 'mul4x3'
            setup = 'var packed = new float[12]; a.extract4x3Matrix(packed); ' if packed else ''
            signature = op + ('(float[])' if packed else f'({M})')
            call = f'var v = new Vector3(-2,3,5); var result = v.{op}({"packed" if packed else "a"}); '
            for field in ('result == v', 'v.x', 'v.y', 'v.z'):
                yield V, signature, start + setup + call + f'return {field};'
        ray = ('var ray = new Ray(new Vector3(3,5,-7),new Vector3(-1,0,4)); '
               'var o = ray.origin; var d = ray.direction; var result = ray.mul(a); ')
        for field in ('result == ray && o == ray.origin && d == ray.direction', 'o.x', 'o.y', 'o.z', 'd.x', 'd.y', 'd.z'):
            yield RAY, f'mul({M})', start + ray + f'return {field};'
        box = ('var b = new BoundingBox(new Vector3(-2,1,3),new Vector3(4,3,5)); '
               'var lo = b.min; var hi = b.max; ')
        for signature, expr in ((f'mul({M})','b.mul(a)'), (f'ext({BOX},{M})','b.ext(b,a)'),
                                (f'ext({BOX},{M})','b.ext(new BoundingBox(new Vector3(-1,2,3),new Vector3(3,5,4)),a)')):
            for field in ('result == b && b.min == lo && b.max == hi', 'lo.x', 'lo.y', 'lo.z', 'hi.x', 'hi.y', 'hi.z',
                          'b.getWidth()', 'b.getHeight()', 'b.getDepth()', 'b.getCenterX()', 'b.getCenterY()', 'b.getCenterZ()'):
                yield BOX, signature, start + box + f'var result = {expr}; return {field};'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object matrix4Case{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=[0-9])f\b', '', body.replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)'))
            body = body.replace('Matrix4[] empty = new Matrix4[0]', 'const empty: Matrix4[] = []')
            body = body.replace('float[] weights = new float[0]', 'const weights: number[] = []')
            body = re.sub(r'new (?:float|Matrix4)\[\]\{([^}]*)\}', r'[\1]', body)
            body = re.sub(r'new float\[(\d+)\]', r'new Array<number>(\1)', body)
            yield f'function matrix4Case{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'matrix4Case{i}()'
