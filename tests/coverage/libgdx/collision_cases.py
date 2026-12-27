"""Evaluate libGDX collision primitives, including aliasing and cached bounds."""

import re

PACKAGE = 'com.badlogic.gdx.math.collision.'
CLASSES = ('Sphere', 'Segment', 'Ray', 'BoundingBox')
SPHERE, SEGMENT, RAY, BOX = (PACKAGE + name for name in CLASSES)
PLANE = 'com.badlogic.gdx.math.Plane'
V = 'com.badlogic.gdx.math.Vector3'
XYZ = 'float,float,float'
A = 'new Vector3(2,-3,4)'
B = 'new Vector3(0,3,4)'
ZERO = 'new Vector3()'
BOX_EXPR = 'new BoundingBox(new Vector3(3,-1,8),new Vector3(-5,7,2))'


def fixtures():
    yield RAY, 'toString()', f'return new Ray({A},{B}).toString();'
    yield BOX, 'toString()', f'return {BOX_EXPR}.toString();'
    yield BOX, 'toString()', 'return new BoundingBox().inf().toString();'
    yield PLANE, 'toString()', f'return new Plane({B},-2.5f).toString();'
    for radius in ('0', '1', '-2', '0.25f', '123.5f', '-0.0f'):
        start = f'var c = {A}; var s = new Sphere(c,{radius}); '
        yield SPHERE, f'<init>({V},float)', start + 'c.setZero(); return s.center.y;'
        yield SPHERE, 'center', start + 's.center.add(3,4,5); return s.center.z + c.z;'
        yield SPHERE, 'radius', start + 's.radius += 1; return s.radius;'
        for name in ('volume', 'surfaceArea', 'hashCode'):
            yield SPHERE, name + '()', start + f'return s.{name}();'
        for other in ['null', ZERO, f'new Sphere(c,{radius})', f'new Sphere({B},{radius})', 'new Sphere(c,0)']:
            yield SPHERE, 'equals(java.lang.Object)', start + f'return s.equals({other});'
    for distance in ('0', '2.999f', '3', '3.001f', '-3', '4'):
        yield SPHERE, f'overlaps({SPHERE})', (
            f'var a = new Sphere({ZERO},2); return a.overlaps(new Sphere(new Vector3({distance},0,0),1));')
    yield SPHERE, 'radius', f'var a = new Sphere({ZERO},0); a.radius = 16777217; return a.radius - 16777216;'

    for a, b in [(A, B), (A, A), (ZERO, A), (B, ZERO), ('new Vector3(0.125f,-2.5f,19)', A)]:
        start = f'var a = {a}; var b = {b}; var s = new Segment(a,b); '
        yield SEGMENT, f'<init>({V},{V})', start + 'a.setZero(); b.setZero(); return s.a.y + s.b.z;'
        yield SEGMENT, f'<init>({XYZ},{XYZ})', start + 'return new Segment(a.x,a.y,a.z,b.x,b.y,b.z).equals(s);'
        for field in 'ab':
            yield SEGMENT, field, start + f's.{field}.add(1,2,3); return s.len2();'
        for name in ('len', 'len2', 'hashCode'):
            yield SEGMENT, name + '()', start + f'return s.{name}();'
        for other in ('s', 'null', 'a', 'new Segment(a,b)', 'new Segment(b,a)'):
            yield SEGMENT, 'equals(java.lang.Object)', start + f'return s.equals({other});'

    yield RAY, '<init>()', 'var r = new Ray(); return r.origin.len2() + r.direction.len2();'
    for d in (B, ZERO, 'new Vector3(1,0,0)', 'new Vector3(-2.5f,5,-1)', 'new Vector3(7,12,23)'):
        start = f'var o = {A}; var d = {d}; var r = new Ray(o,d); '
        yield RAY, f'<init>({V},{V})', start + 'o.setZero(); d.setZero(); return r.origin.x + r.direction.y;'
        yield RAY, 'origin', start + 'r.origin.add(3,2,1); return o.z + r.origin.z;'
        yield RAY, 'direction', start + 'r.direction.scl(3); return r.direction.len();'
        yield RAY, 'cpy()', start + 'r.direction.scl(3); var p = r.cpy(); r.origin.setZero(); return p.origin.x + p.direction.len();'
        yield RAY, 'hashCode()', start + 'return r.hashCode();'
        for other in ('r', 'null', 'd', 'new Ray(o,d)', 'new Ray(d,o)', 'new Segment(o,d)'):
            yield RAY, 'equals(java.lang.Object)', start + f'return r.equals({other});'
        for signature, args in [(f'{V},{V}', 'o,d'), (f'{XYZ},{XYZ}', 'o.x,o.y,o.z,d.x,d.y,d.z'), (RAY, 'r')]:
            set_ray = start + f'var p = new Ray(); var original = p.direction; var q = p.set({args}); '
            yield RAY, f'set({signature})', set_ray + 'return q == p && original == p.direction;'
            yield RAY, f'set({signature})', set_ray + 'r.origin.setZero(); r.direction.setZero(); return p.origin.y + p.direction.z;'
        for out in ('new Vector3()', 'r.origin', 'r.direction'):
            for distance in (-5, 0, 7):
                yield RAY, f'getEndPoint({V},float)', start + (
                    f'var out = {out}; var p = r.getEndPoint(out,{distance}); '
                    'return p == out ? out.x * 4 + out.y * 2 + out.z : -12345;')
    yield RAY, f'set({V},{V})', f'var r = new Ray({A},{B}); r.set(r.direction,r.origin); return r.direction.x;'
    yield from box_fixtures()
    yield from plane_fixtures()


def plane_fixtures():
    for signature, args in [('', ''), (f'{V},float', 'normal,-4'), (f'{V},{V}', 'normal,point'),
                            (f'{V},{V},{V}', 'point,normal,new Vector3(7,0,1)'),
                            (f'{V},{V},{V}', 'point,point,point')]:
        start = f'var normal = {B}; var point = {A}; var plane = new Plane({args}); '
        yield PLANE, f'<init>({signature})', start + 'normal.setZero(); point.setZero(); return plane.normal.len2() + plane.d;'
        yield PLANE, 'normal', start + 'plane.normal.set(1,-2,3); return plane.distance(point);'
        yield PLANE, 'd', start + 'plane.d = 16777217; return plane.d - 16777216;'
        yield PLANE, 'getNormal()', start + 'return plane.normal == plane.getNormal();'
        yield PLANE, 'getD()', start + 'return plane.getD();'
        for x, y, z in [(0,0,0), (2,-3,4), (0,3,4), (0,-3,-4), (1,0,0)]:
            coords = f'{x},{y},{z}'
            v = f'new Vector3({coords})'
            yield PLANE, f'distance({V})', start + f'return plane.distance({v});'
            yield PLANE, f'isFrontFacing({V})', start + f'return plane.isFrontFacing({v});'
            yield PLANE, f'testPoint({V})', start + f'return plane.testPoint({v}).name();'
            yield PLANE, f'testPoint({XYZ})', start + f'return plane.testPoint({coords}).ordinal();'
    for signature, args in [(PLANE, f'new Plane({A},9)'), (f'{V},{V}', f'{A},{B}'),
                            (f'{V},{V},{V}', f'{A},{B},new Vector3(1,2,3)'),
                            (f'{XYZ},float', '0,3,4,-5'), (f'{XYZ},{XYZ}', '2,-3,4,0,3,4')]:
        start = f'var p = new Plane(); var before = p.normal; p.set({args}); '
        for expr in ('before == p.normal', 'p.getD()', 'p.normal.x', 'p.normal.y', 'p.normal.z'):
            yield PLANE, f'set({signature})', start + f'return {expr};'
    for side, z in [('OnPlane', 2), ('Back', 1), ('Front', 3)]:
        yield PLANE, f'testPoint({XYZ})', (f'var p = new Plane(new Vector3(0,0,4),-2); '
                                          f'return p.testPoint(0,0,{z}) == PlaneSide.{side};')


def box_fixtures():
    start = f'var box = {BOX_EXPR}; '
    yield BOX, '<init>()', 'var b = new BoundingBox(); return b.isValid() && b.min.isZero() && b.max.isZero();'
    yield BOX, f'<init>({V},{V})', f'var a = {A}; var b = new BoundingBox(a,{B}); a.setZero(); return b.max.x;'
    yield BOX, f'<init>({BOX})', start + 'var b = new BoundingBox(box); box.clr(); return b.min.x + b.max.y;'
    for field in ('min', 'max'):
        yield BOX, field, start + f'var v = box.{field}; box.clr(); return v == box.{field} && v.isZero();'
        yield BOX, 'update()', start + f'box.{field}.x += 3; var x = box.getCenterX(); box.update(); return x + box.getCenterX();'
    for state in ('', 'box.inf(); ', 'box.clr(); ', 'box.min.x = 8; ', 'box.min.y = 10; box.update(); '):
        source = start + state
        for name in ('getCenterX', 'getCenterY', 'getCenterZ', 'getWidth', 'getHeight', 'getDepth', 'isValid'):
            yield BOX, name + '()', source + f'return box.{name}();'
        for other in (BOX_EXPR, 'new BoundingBox()', 'new BoundingBox().inf()',
                      'new BoundingBox(new Vector3(3,0,3),new Vector3(5,2,5))',
                      'new BoundingBox(new Vector3(4,0,3),new Vector3(5,2,5))'):
            for op in ('contains', 'intersects'):
                yield BOX, f'{op}({BOX})', source + f'return box.{op}({other});'
        for point in ('-5,-1,2', '3,7,8', '0,0,3', '0,0,1', '3,8,8', '4,7,8'):
            yield BOX, f'contains({V})', source + f'return box.contains(new Vector3({point}));'
    for name in ['getMin', 'getMax', 'getCenter', 'getDimensions'] + [f'getCorner{i:03b}' for i in range(8)]:
        body = start + f'var out = new Vector3(); var value = box.{name}(out); '
        yield BOX, f'{name}({V})', body + 'return value == out;'
        for field in 'xyz':
            yield BOX, f'{name}({V})', body + f'return out.{field};'
        yield BOX, f'{name}({V})', body + 'out.setZero(); return box.min.x + box.max.z;'
    for signature, expr in [
            ('inf()', 'inf()'), ('clr()', 'clr()'),
            (f'set({V},{V})', f'set({B},{A})'), (f'set({BOX})', f'set(new BoundingBox({A},{B}))'),
            (f'ext({V})', 'ext(new Vector3(-9,20,5))'), (f'ext({XYZ})', 'ext(-7,-10,2)'),
            (f'ext({V},float)', f'ext({A},7)'), (f'ext({BOX})', f'ext(new BoundingBox({A},{B}))')]:
        for initial in ('', 'box.inf(); '):
            body = start + initial + f'var result = box.{expr}; '
            yield BOX, signature, body + 'return result == box;'
            yield BOX, signature, body + 'return box.isValid();'
            for measure in ('getWidth', 'getHeight', 'getDepth', 'getCenterX', 'getCenterY', 'getCenterZ'):
                yield BOX, signature, body + f'return box.{measure}();'
    for data in ('', A, f'{A},{B},new Vector3(7,9,-2)'):
        body = start + f'var result = box.set(new Vector3[]{{{data}}}); '
        for expr in ('result == box', 'box.isValid()', 'box.getWidth()', 'box.getCenterY()', 'box.getDepth()'):
            yield BOX, f'set({V}[])', body + f'return {expr};'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            body = body.replace('new Vector3[]{}', 'new Vector3[0]')
            yield f'static Object collisionCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=[0-9])f\b', '', body.replace('var ', 'const '))
            body = body.replace('new Vector3[]{}', 'new Array<Vector3>()')
            body = re.sub(r'new Vector3\[\]\{([^}]*)\}', r'[\1]', body)
            yield f'function collisionCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'collisionCase{i}()'
