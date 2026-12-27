"""Observable component writes, axis constants, value equality and static geometry."""

import re


def rotations():
    for name, angle in [('rotate', '-25'), ('rotateRad', '1.5f')]:
        for axis in ('1,-2,3', '0,0,0', '0,1,0'):
            yield f'{name}(Vector3,float)', '2,3,-5', f'{name}(new Vector3({axis}),{angle})'
            yield f'{name}(float,float,float,float)', '2,3,-5', f'{name}({angle},{axis})'
        yield f'{name}(Vector3,float)', '1,-2,3', f'{name}(a,0)'
    for angles in ('0,0', '1.5f,-3.1f', '6.1f,2.25f'):
        yield 'setFromSpherical(float,float)', '3,4,5', f'setFromSpherical({angles})'
    for target in ('0,1,0', '-1,0,0', '1,0,0', '0,0,0', '0.6f,0,-0.8f'):
        for weight in ('0.5f', '1.2f'):
            yield 'slerp(Vector3,float)', '1,0,0', f'slerp(new Vector3({target}),{weight})'


def parsing(dim):
    for coords in [(' 1.25f ', '-2.5D', '+3E1'), ('0x1.2p2', '-0x1p-1', '.5'),
                   ('-0', 'Infinity', '-Infinity'), ('NaN', '2.', '1.25e-2')]:
        text = ','.join((coords + ('-4.125',))[:dim])
        yield f'var result = v.fromString("({text})"); return result == v;'
        yield f'return v.fromString("({text})").toString();'
    for value in ('', 'bad', '0x10', 'NaNf', 'infinity', '1e', '2,4', '1 2'):
        text = '1,' * (dim - 1) + value
        yield f'try {{ v.fromString("({text})"); return "accepted"; }} catch (Exception e) {{ return v.toString(); }}'


def cases():
    for coords in ('1,-2,3', '-0.0f,0.001f,0.0001f', '1.0e7f,3.125f,-6.25f'):
        yield 'Vector3', 'toString()', f'new Vector3({coords}).toString()'
    for i, (signature, _, _) in enumerate(rotations()):
        for field in ('same', 'x', 'y', 'z'):
            yield 'Vector3', signature, f'rotation{i}{field}()'
    for dim in (2, 3):
        vector = f'Vector{dim}'
        for i, _ in enumerate(parsing(dim)):
            yield vector, 'fromString(java.lang.String)', f'vectorParse{dim}_{i}()'
        yield vector, 'toString()', f'new {vector}().toString()'
        fields = 'xyz'[:dim]
        values = ['3', '-4', '12'][:dim]
        v = f'new {vector}({",".join(values)})'
        for axis in (*fields.upper(), 'Zero', 'One'):
            for field in fields:
                yield vector, axis, f'{vector}.{axis}.{field}'
            yield vector, axis, f'{vector}.{axis} == {vector}.{axis}'
        for field in fields:
            yield vector, field, f'vectorWrite{dim}{field}()'
        for coords in (values, ['0'] * dim, ['-2.5f', '0.125f', '-8'][:dim],
                       ['-3', '-4', '5'][:dim], ['-1', '7', '0'][:dim]):
            single = ','.join(coords)
            pair = ','.join(coords + values)
            other = f'new {vector}({single})'
            for method in ('len', 'len2', *(['angleDeg', 'angleRad'] if dim == 2 else [])):
                yield vector, method + '(' + ','.join(['float'] * dim) + ')', f'{vector}.{method}({single})'
            for method in ('dot', 'dst', 'dst2'):
                yield vector, method + '(' + ','.join(['float'] * (2 * dim)) + ')', f'{vector}.{method}({pair})'
            yield vector, f'idt({vector})', f'{v}.idt({other})'
            yield vector, 'equals(java.lang.Object)', f'{v}.equals({other})'
            yield vector, 'hashCode()', f'{other}.hashCode()'
        negative_zero = f'new {vector}(' + ','.join(['-0.0f'] + ['0'] * (dim - 1)) + ')'
        yield vector, 'hashCode()', f'{negative_zero}.hashCode()'
        yield vector, 'equals(java.lang.Object)', f'new {vector}().equals({negative_zero})'
        yield vector, f'idt({vector})', f'new {vector}().idt({negative_zero})'
        yield vector, 'equals(java.lang.Object)', f'{v}.equals(null)'
        yield vector, 'equals(java.lang.Object)', f'{v}.equals(new Vector{5 - dim}())'
        yield vector, 'equals(java.lang.Object)', f'{v}.equals("other")'
        # Equal prefixes must not hide a different final coordinate.
        last = f'new {vector}({",".join(values[:-1] + ["13"])})'
        yield vector, 'equals(java.lang.Object)', f'{v}.equals({last})'
        yield vector, f'idt({vector})', f'{v}.idt({last})'
    yield 'Vector2', 'dot(Vector2)', 'new Vector2(4097,4096).dot(new Vector2(4097,-4098))'
    yield 'Vector3', 'dot(Vector3)', 'new Vector3(16777216,1,-16777216).dot(new Vector3(1,1,1))'
    yield 'Vector2', 'dot(float,float,float,float)', 'Vector2.dot(4097,4096,4097,-4098)'
    yield 'Vector3', 'dot(float,float,float,float,float,float)', 'Vector3.dot(16777216,1,-16777216,1,1,1)'
    yield 'Vector3', '<init>(float[])', 'vectorShortNew()'
    yield 'Vector3', 'set(float[])', 'vectorShortSet()'
    for field in 'xyz':
        yield 'Vector3', '<init>(Vector2,float)', f'new Vector3(new Vector2(3,-4),7).{field}'
        yield 'Vector3', 'set(Vector2,float)', f'new Vector3(8,9,10).set(new Vector2(-7,6),-5).{field}'
        yield 'Vector3', '<init>(float[])', f'vectorArrayNew{field}()'
        yield 'Vector3', 'set(float[])', f'vectorArraySet{field}()'


def helpers(language):
    java = language == 'java'
    for i, (_, coords, call) in enumerate(rotations()):
        for field in ('same', 'x', 'y', 'z'):
            result = 'result == a' if field == 'same' else 'a.' + field
            name = f'rotation{i}{field}'
            if java:
                yield f'static Object {name}() {{ var a = new Vector3({coords}); var result = a.{call}; return {result}; }}\n'
            else:
                expr = re.sub(r'(?<=[0-9])f\b', '', call)
                yield f'function {name}(): any {{ const a = new Vector3({coords}); const result = a.{expr}; return {result}; }}\n'
    for dim in (2, 3):
        for i, body in enumerate(parsing(dim)):
            name = f'vectorParse{dim}_{i}'
            coords = ','.join(['8', '-4', '6'][:dim])
            body = f'var v = new Vector{dim}({coords}); ' + body
            if java:
                yield f'static Object {name}() {{ {body} }}\n'
            else:
                body = body.replace('var ', 'const ').replace('Exception e', 'e')
                yield f'function {name}(): any {{ {body} }}\n'
        for field in 'xyz'[:dim]:
            name = f'vectorWrite{dim}{field}'
            function = f'static float {name}()' if java else f'function {name}(): number'
            decl = f'Vector{dim}' if java else 'const'
            yield (f'{function} {{ {decl} v = new Vector{dim}(); v.{field} = 16777217; '
                   f'return v.{field} - 16777216; }}\n')
    for field in 'xyz':
        for mode in ('New', 'Set'):
            name = f'vectorArray{mode}{field}'
            function = f'static float {name}()' if java else f'function {name}(): number'
            data = 'float[] a = new float[]{-4,5,9,10}; Vector3' if java else 'const a = [-4,5,9,10]; const'
            create = 'new Vector3(a)' if mode == 'New' else 'new Vector3().set(a)'
            yield (f'{function} {{ {data} v = {create}; a[0]=0; a[1]=0; a[2]=0; '
                   f'return v.{field}; }}\n')
    for mode in ('New', 'Set'):
        name = f'vectorShort{mode}'
        function = f'static int {name}()' if java else f'function {name}(): number'
        data = 'new float[]{1,2}' if java else '[1,2]'
        create = f'new Vector3({data})' if mode == 'New' else f'new Vector3().set({data})'
        error = 'Exception e' if java else 'e'
        yield f'{function} {{ try {{ {create}; return 0; }} catch ({error}) {{ return 1; }} }}\n'
