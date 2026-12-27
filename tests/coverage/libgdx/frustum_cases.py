"""Compare clipped volumes against the native libGDX projection reference."""

import re

from matrix4_cases import BOX, M, V

OBB = 'com.badlogic.gdx.math.collision.OrientedBoundingBox'
F = 'com.badlogic.gdx.math.Frustum'
BASE = 'var f = new Frustum(); '
IDENTITY = BASE + 'f.update(new Matrix4()); '


def fixtures():
    for expr in ('f.planes.length', 'f.planePoints.length', 'f.planes[1].normal.len()',
                 'f.planePoints[1].len()', 'f.pointInFrustum(-100,200,300)'):
        yield '<init>()', BASE + f'return {expr};'
    for field in ('planes', 'planePoints'):
        yield field, BASE + f'return f.{field}[0] != f.{field}[1];'
        yield field, BASE + f'var old = f.{field}[0]; f.update(new Matrix4()); return old == f.{field}[0];'
    yield 'planes', IDENTITY + 'f.planes[2].d = -2; return f.pointInFrustum(0,0,0);'
    yield 'planePoints', IDENTITY + 'f.planePoints[0].z = -3; return f.pointInFrustum(0,0,-2);'
    for matrix in ('new Matrix4()', 'new Matrix4().setToTranslationAndScaling(3,-2,1,2,3,4)',
                   'new Matrix4().setToProjection(1,16,60,1.5f).inv()'):
        start = BASE + f'f.update({matrix}); '
        for i in range(8):
            for field in 'xyz':
                yield f'update({M})', start + f'return f.planePoints[{i}].{field};'
        for i in range(6):
            for field in ('normal.x', 'normal.y', 'normal.z', 'd'):
                yield f'update({M})', start + f'return f.planes[{i}].{field};'
    for coords in ('0,0,0', '1,-1,1', '0,-2,0', '2,0,0', '0,0,2', '-3,0,0', '0,3,0', '0,0,-3'):
        for kind, args in ((V, 'new Vector3(' + coords + ')'), ('float,float,float', coords)):
            yield f'pointInFrustum({kind})', IDENTITY + f'return f.pointInFrustum({args});'
            for name in ('sphereInFrustum', 'sphereInFrustumWithoutNearFar'):
                yield f'{name}({kind},float)', IDENTITY + f'return f.{name}({args},1);'
        yield f'boundsInFrustum({V},{V})', IDENTITY + f'return f.boundsInFrustum(new Vector3({coords}),new Vector3(2,2,2));'
        yield 'boundsInFrustum(float,float,float,float,float,float)', IDENTITY + f'return f.boundsInFrustum({coords},1,1,1);'
        box = f'new BoundingBox(new Vector3({coords}).sub(1,1,1),new Vector3({coords}).add(1,1,1))'
        yield f'boundsInFrustum({BOX})', IDENTITY + f'return f.boundsInFrustum({box});'
    for x in ('1.49f', '1.5f', '1.51f'):
        yield f'boundsInFrustum({V},{V})', IDENTITY + f'return f.boundsInFrustum(new Vector3({x},0,0),new Vector3(1,2,3));'
        yield 'boundsInFrustum(float,float,float,float,float,float)', IDENTITY + f'return f.boundsInFrustum({x},0,0,0.5f,1,1.5f);'


    for x in (0, 2, 4):
        yield f'boundsInFrustum({OBB})', (IDENTITY + BOX_INIT +
            f'var t = new Matrix4().setToTranslation({x},0,0).rotate(0,0,1,45); '
            'return f.boundsInFrustum(new OrientedBoundingBox(b,t));')


BOX_INIT = 'var b = new BoundingBox(new Vector3(-1,-2,-3),new Vector3(1,2,3)); '
ROTATED = BOX_INIT + ('var t = new Matrix4().setToTranslation(4,-3,2).rotate(0,0,1,30); '
                      'var a = new OrientedBoundingBox(b,t); ')


def oriented():
    yield '<init>()', 'return new OrientedBoundingBox().getVertices()[0].len();'
    yield f'<init>({BOX})', BOX_INIT + 'var a = new OrientedBoundingBox(b); b.clr(); return a.getVertices()[7].y;'
    yield f'<init>({BOX},{M})', ROTATED + 't.idt(); b.clr(); return a.getVertices()[2].x;'
    yield 'transform', ROTATED + 'return a.transform.val[12];'
    yield 'getTransform()', ROTATED + 'return a.getTransform() == a.transform;'
    yield 'getTransform()', ROTATED + 'return a.getTransform().val[13];'
    yield 'getBounds()', ROTATED + 'return a.getBounds().getDepth();'
    yield 'getVertices()', ROTATED + 'return a.getVertices().length;'
    yield 'getVertices()', ROTATED + 'var v = a.getVertices()[2]; a.setTransform(new Matrix4()); return v == a.getVertices()[2];'
    for i in range(8):
        corner = f'getCorner{i:03b}'
        for c in 'xyz':
            yield f'{corner}({V})', ROTATED + f'var v = new Vector3(); return a.{corner}(v) == v ? v.{c} : -999;'
            yield 'getVertices()', ROTATED + f'return a.getVertices()[{i}].{c};'
    for signature, change in [(f'setBounds({BOX})', 'a.setBounds(new BoundingBox());'),
                              (f'setTransform({M})', 'a.setTransform(new Matrix4());'),
                              (f'set({BOX},{M})', 'a.set(b,new Matrix4().setToScaling(2,3,4));'),
                              (f'mul({M})', 'a.mul(new Matrix4().setToTranslation(-2,1,4));')]:
        for c in 'xyz':
            yield signature, ROTATED + 'var v = a.getVertices()[7]; ' + change + f' return v.{c};'
    yield f'set({BOX},{M})', ROTATED + 'return a.set(b,t) == a;'
    yield f'setTransform({M})', ROTATED + ('try { a.setTransform(new Matrix4().setToScaling(1,0,1)); return false; } '
                                           'catch (Exception e) { return true; }')
    yield 'transform', ROTATED + 'a.transform.val[12] = 8; return a.getVertices()[7].x;'
    yield f'setTransform({M})', ROTATED + 'a.transform.val[12] = 8; a.setTransform(a.transform); return a.getVertices()[7].x;'
    for point in ('4,-3,2', '4,-3,5', '4,-3,6', '5,-2,2', '3,-2,2', '0,0,0'):
        yield f'contains({V})', ROTATED + f'return a.contains(new Vector3({point}));'
    for x in (0, 1, 2, 3, 8):
        start = BOX_INIT + 'var a = new OrientedBoundingBox(b); '
        axis = f'new BoundingBox(new Vector3({x-1},-1,-1),new Vector3({x+1},1,1))'
        for kind, expr in ((BOX, axis), (OBB, f'new OrientedBoundingBox({axis})'),
                           (OBB, f'new OrientedBoundingBox(b,new Matrix4().setToTranslation({x},1,2).rotate(1,2,3,40))')):
            for method in ('contains', 'intersects'):
                yield f'{method}({kind})', start + f'return a.{method}({expr});'
                yield f'{method}({kind})', ROTATED + f'return a.{method}({expr});'


def all_fixtures():
    for owner, group in ((F, fixtures), (OBB, oriented)):
        for signature, body in group():
            yield owner, signature, body


def helpers(language):
    for i, (_, _, body) in enumerate(all_fixtures()):
        if language == 'java':
            yield f'static Object frustumCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=[0-9])f\b', '', body.replace('var ', 'const ').replace('Exception e', 'e'))
            yield f'function frustumCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, signature, _) in enumerate(all_fixtures()):
        yield owner, signature, f'frustumCase{i}()'
