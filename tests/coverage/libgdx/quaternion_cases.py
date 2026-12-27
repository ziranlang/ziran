"""Check rotations, component aliasing and mutation against libGDX on the JVM."""

import re

Q = 'com.badlogic.gdx.math.Quaternion'
V = 'com.badlogic.gdx.math.Vector3'
M = 'com.badlogic.gdx.math.Matrix4'
M3 = 'com.badlogic.gdx.math.Matrix3'
F4 = 'float,float,float,float'
START = 'var a = new Quaternion(1,-2,3,-4); '
OTHER = 'new Quaternion(-3,5,7,2)'


def mutations():
    for method in ('mul', 'mulLeft', 'add', 'set'):
        yield f'{method}({Q})', f'{method}({OTHER})'
        yield f'{method}({Q})', f'{method}(a)'
        yield f'{method}({F4})', f'{method}(-3,5,7,2)'
    for method in ('idt', 'nor', 'conjugate'):
        yield method + '()', method + '()'
    yield 'mul(float)', 'mul(-1.5f)'
    for method in ('set', 'setFromAxis', 'setFromAxisRad'):
        yield f'{method}({V},float)', f'{method}(new Vector3(0,0,0),42)'
        yield f'{method}({V},float)', f'{method}(new Vector3(-1,3,2),-4.25f)'
        if method != 'set':
            yield f'{method}({F4})', f'{method}(-1,2,3,-450)'
    for method in ('setEulerAngles', 'setEulerAnglesRad'):
        yield method + '(float,float,float)', method + '(1.25f,-2,3)'


def rotation_cases():
    f3 = 'float,float,float'
    for left, right in [('1,0,0', '0,1,0'), ('1,0,0', '-1,0,0'), ('1,2,-3', '2,-4,8')]:
        yield f'setFromCross({V},{V})', f'setFromCross(new Vector3({left}),new Vector3({right}))'
        yield f'setFromCross({f3},{f3})', f'setFromCross({left},{right})'
    for power in ('0', '-0.5f', '1.5f'):
        yield 'exp(float)', f'exp({power})'
    for target in ('a', 'new Quaternion()', 'new Quaternion(0.5f,0.5f,0.5f,0.5f)', 'new Quaternion(0,0,0,-1)'):
        yield f'slerp({Q},float)', f'slerp({target},0.37f)'
    for items in ('a', 'new Quaternion(1,0,0,0),new Quaternion(0,1,0,0),a'):
        array = 'new Quaternion[]{' + items + '}'
        yield f'slerp({Q}[])', f'slerp({array})'
        yield f'slerp({Q}[],float[])', 'slerp(' + array + ',new float[]{0.2f,0.5f,0.3f})'


def basis_cases():
    signature = ','.join(['float'] * 9)
    for values in ('1,0,0,0,-1,0,0,0,-1', '-1,0,0,0,1,0,0,0,-1', '-1,0,0,0,-1,0,0,0,1',
                   '2,-5,1,-3,4,7,3,-5,6', '0,0,0,0,1,0,0,0,1'):
        yield f'setFromAxes({signature})', f'setFromAxes({values})'
        yield f'setFromAxes(boolean,{signature})', f'setFromAxes(true,{values})'
    for owner, expr in [(M3, 'new Matrix3(new float[]{2,-3,3,-5,4,-5,1,7,6})'),
                        (M, 'new Matrix4(new Vector3(1,2,3),new Quaternion().setEulerAngles(20,30,40),new Vector3(2,3,-4))')]:
        yield f'setFromMatrix({owner})', f'setFromMatrix({expr})'
        yield f'setFromMatrix(boolean,{owner})', f'setFromMatrix(true,{expr})'


def fixtures():
    for values in ('', '0,-0.0f,1,-7', '0.1f,-2.34567f,10.5f,1000.0f',
                   '0.001f,0.0001f,9999999,10000000', '1.2345678e-23f,9.9e15f,1.4e-45f,3.4028235e38f',
                   '999.99994f,0.33333334f,1.17549435e-38f,16777217'):
        yield Q, 'toString()', f'return new Quaternion({values}).toString();'
    yield Q, 'toString()', 'return new Quaternion().setEulerAngles(37,12,90).toString();'
    for sig, expr in basis_cases():
        for field in ('result == a', 'a.x', 'a.y', 'a.z', 'a.w'):
            yield Q, sig, START + f'var result = a.{expr}; return {field};'
    for sig, args in [(Q, 'a'), (f'{Q},boolean', 'a,true')]:
        for field in ('result == a', 'a.x', 'a.y', 'a.z', 'a.w'):
            yield M, f'getRotation({sig})', START + ('var m = new Matrix4(new Vector3(1,2,3),'
                'new Quaternion().setEulerAngles(20,30,40),new Vector3(2,3,-4)); '
                f'var result = m.getRotation({args}); return {field};')
    for base in ('new Quaternion()', 'new Quaternion().setEulerAngles(-13,47,22)'):
        for sig, call in rotation_cases():
            for field in ('result == a', 'a.x', 'a.y', 'a.z', 'a.w'):
                yield Q, sig, f'var a = {base}; var result = a.{call}; return {field};'
    for axis in ('0,0,1', '0,1,0', '-1,0,0'):
        for sig, arg in [(V, f'new Vector3({axis})'), ('float,float,float', axis)]:
            for op in ('getAngleAround', 'getAngleAroundRad'):
                yield Q, f'{op}({sig})', START + f'return a.{op}({arg});'
                yield Q, f'{op}({sig})', f'return new Quaternion(0,0,0,0).{op}({arg});'
            for obj in ('swing', 'twist'):
                for field in 'xyzw':
                    yield Q, f'getSwingTwist({sig},{Q},{Q})', START + (
                        'var swing = new Quaternion(); var twist = new Quaternion(); '
                        f'a.getSwingTwist({arg},swing,twist); return {obj}.{field};')

    for field in 'xyzw':
        yield Q, field, START + f'a.{field} = 4.25f; return a.len2();'
        yield Q, '<init>()', f'return new Quaternion().{field};'
        yield Q, f'<init>({F4})', START + f'return a.{field};'
        yield Q, f'<init>({V},float)', f'return new Quaternion(new Vector3(2,3,4),-70).{field};'
        for sig, expr in [(f'<init>({Q})', 'new Quaternion(a)'), ('cpy()', 'a.cpy()')]:
            yield Q, sig, START + f'var b = {expr}; a.idt(); return b.{field};'
    for sig, expr in mutations():
        for field in ('a == result', 'a.x', 'a.y', 'a.z', 'a.w'):
            yield Q, sig, START + f'var result = a.{expr}; return {field};'
    for method in ('len', 'len2'):
        yield Q, f'{method}({F4})', f'return Quaternion.{method}(1,-2,3,-4);'
        yield Q, method + '()', START + f'return a.{method}();'
    yield Q, f'dot({F4},{F4})', 'return Quaternion.dot(1,-2,3,-4,-3,5,7,2);'
    yield Q, f'dot({F4})', START + 'return a.dot(-3,5,7,2);'
    yield Q, f'dot({Q})', START + f'return a.dot({OTHER});'
    for arg in ('a', 'a.cpy()', 'null', 'new Vector3()', OTHER, 'new Quaternion(1,-2,3,4)'):
        yield Q, 'equals(java.lang.Object)', START + f'return a.equals({arg});'
    for expr in ('new Quaternion()', 'new Quaternion(0,0,0,0)', 'new Quaternion(0.003f,0,0,1)',
                 'new Quaternion(1,-2,3,-4)', 'new Quaternion(0,-0.0f,0,1)'):
        for sig, call in [('isIdentity()', 'isIdentity()'), ('isIdentity(float)', 'isIdentity(0.01f)'),
                          ('hashCode()', 'hashCode()'), ('nor()', 'nor().w')]:
            yield Q, sig, f'return {expr}.{call};'
    for expr in ('new Quaternion()', 'new Quaternion(1,2,3,4)', 'new Quaternion().setEulerAngles(40,30,-15)',
                 'new Quaternion(0,0,0.8f,0.625f)', 'new Quaternion(0,0,-0.8f,0.625f)'):
        for method in ('getGimbalPole', 'getYaw', 'getPitch', 'getRoll', 'getYawRad', 'getPitchRad',
                       'getRollRad', 'getAngle', 'getAngleRad'):
            yield Q, method + '()', f'return {expr}.{method}();'
    for expr in ('new Quaternion()', 'new Quaternion(1,2,-3,4)', 'new Quaternion().setFromAxis(2,-1,3,55)'):
        for method in ('getAxisAngle', 'getAxisAngleRad'):
            for value in ('angle', 'v.x', 'v.y', 'v.z', 'a.w'):
                yield Q, f'{method}({V})', (f'var a = {expr}; var v = new Vector3(1,2,3); '
                                            f'var angle = a.{method}(v); return {value};')
    for i in (0, 4, 8):
        yield Q, 'toMatrix(float[])', START + ('var dst = new float[9]; try { a.toMatrix(dst); return 0; } '
                                              'catch (Exception e) { return dst[' + str(i) + ']; }')
    for expr in ('new Quaternion(1,-2,3,4)', 'new Quaternion().setEulerAngles(-10,20,30)'):
        start = f'var a = {expr}; '
        for owner, sig, call in ((Q, f'transform({V})', 'a.transform(v)'), (V, f'mul({Q})', 'v.mul(a)')):
            for field in ('result == v', 'v.x', 'v.y', 'v.z', 'a.w'):
                yield owner, sig, start + f'var v = new Vector3(-2,3,5); var result = {call}; return {field};'
        for index in range(16):
            yield Q, 'toMatrix(float[])', start + f'var dst = new float[16]; a.toMatrix(dst); return dst[{index}];'
            yield M, f'<init>({Q})', start + f'return new Matrix4(a).val[{index}];'
            yield M, f'set({Q})', start + f'return new Matrix4().setToTranslation(7,8,9).set(a).val[{index}];'


    f3 = 'float,float,float'
    for sig, expr in [(f'<init>({V},{Q},{V})', 'new Matrix4(p,a,s)'),
                      (f'set({V},{Q})', 'new Matrix4().set(p,a)'),
                      (f'set({V},{Q},{V})', 'new Matrix4().set(p,a,s)'),
                      (f'set({F4})', 'new Matrix4().set(1,-2,3,-4)'),
                      (f'set({f3},{F4})', 'new Matrix4().set(3,2,-1,1,-2,3,-4)'),
                      (f'set({f3},{F4},{f3})', 'new Matrix4().set(3,2,-1,1,-2,3,-4,-2,0.5f,0)')]:
        for i in range(16):
            yield M, sig, START + ('var p = new Vector3(3,2,-1); var s = new Vector3(-2,0.5f,0); '
                                    f'return {expr}.val[{i}];')


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object quaternionCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=[0-9])f\b', '', body.replace('var ', 'const '))
            body = re.sub(r'new float\[(\d+)\]', r'new Array<number>(\1)', body.replace('catch (Exception e)', 'catch (e)'))
            body = re.sub(r'new (?:float|Quaternion)\[\]\{([^}]*)\}', r'[\1]', body)
            yield f'function quaternionCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'quaternionCase{i}()'
