"""3D Intersector queries, including hit locations and output left unchanged on misses."""
import re

MATH = 'com.badlogic.gdx.math.'
OWNER = MATH + 'Intersector'
V, P, F, M = (MATH + name for name in ('Vector3', 'Plane', 'Frustum', 'Matrix4'))
R, B, O = (MATH + 'collision.' + name for name in ('Ray', 'BoundingBox', 'OrientedBoundingBox'))
IMPORTS = [(OWNER, 'geometry.c'), (M, 'math.c')] + [(name, 'vector3.c') for name in (R, B, O, V, P, F)]
BOX = 'var box=new BoundingBox(new Vector3(-2,-1,-3),new Vector3(2,1,3)); '
TRI = 'new Vector3(0,0,0),new Vector3(4,0,0),new Vector3(0,4,0)'


def query(method, types, setup, args, optional=True):
    signature = f'{method}({types},{V})'
    call = f'Intersector.{method}({args},'
    for value in ('hit', 'out.x', 'out.y', 'out.z'):
        yield signature, setup + f'var out=new Vector3(91,92,93); var hit={call}out); return {value};'
    if optional:
        yield signature, setup + f'return {call}null);'


def planes():
    for start, end in ((4,-4), (-4,4), (4,3), (1,3), (2,2), (4,4), (2,0)):
        p = 'var p=new Plane(new Vector3(0,1,0),-2); '
        a, b = f'new Vector3(0,{start},1)', f'new Vector3(8,{end},-3)'
        yield from query('intersectLinePlane', 'float,'*6+P, p, f'0,{start},1,8,{end},-3,p')
        yield from query('intersectSegmentPlane', f'{V},{V},{P}', p, f'{a},{b},p', False)
        yield from query('intersectRayPlane', f'{R},{P}', p, f'new Ray({a},{b}.sub({a})),p')
    for axis in ('0,0,1','1,1,1','1,0,0','0,-1,0'):
        values = f'new Plane(new Vector3(1,0,0),-1),new Plane(new Vector3(0,1,0),3),new Plane(new Vector3({axis}),4)'
        yield from query('intersectPlanes', f'{P},{P},{P}', '', values, False)
    for distance in (-8,-3,-1,0,2,3,8):
        yield f'intersectBoundsPlaneFast({B},{P})', BOX + f'return Intersector.intersectBoundsPlaneFast(box,new Plane(new Vector3(0,0,1),{distance}));'
        yield f'intersectBoundsPlaneFast({V},{V},{V},float)', f'return Intersector.intersectBoundsPlaneFast(new Vector3(1,-2,3),new Vector3(2,1,3),new Vector3(1,-1,0),{distance});'


def rays():
    for origin, direction in (('1,1,5','0,0,-1'), ('1,1,-2','0,0,1'), ('1,1,0','1,0,0'),
                              ('5,0,0','-1,0,0'), ('1,1,5','0,0,1'), ('-1,0,4','1,0,-2'),
                              ('0,0,0','0,0,1'), ('5,5,5','0,0,-1'), ('2,2,5','0,0,-1')):
        ray = f'var ray=new Ray(new Vector3({origin}),new Vector3({direction})); '
        yield from query('intersectRayTriangle', f'{R},{V},{V},{V}', ray, f'ray,{TRI}')
        yield from query('intersectRaySphere', f'{R},{V},float', ray, 'ray,new Vector3(),2')
        yield from query('intersectRayBounds', f'{R},{B}', ray+BOX, 'ray,box')
        yield f'intersectRayBoundsFast({R},{B})', ray+BOX+'return Intersector.intersectRayBoundsFast(ray,box);'
        yield f'intersectRayBoundsFast({R},{V},{V})', ray+'return Intersector.intersectRayBoundsFast(ray,new Vector3(),new Vector3(4,2,6));'
        for transform in ('setToTranslation(1,0,1)', 'setToRotation(0,0,1,90)'):
            setup = ray + BOX + f'var mat=new Matrix4().{transform}; '
            for types,args in ((f'{B},{M}', 'box,mat'), (O, 'new OrientedBoundingBox(box,mat)')):
                yield from query('intersectRayOrientedBounds', f'{R},{types}', setup, 'ray,'+args)
                yield f'intersectRayOrientedBoundsFast({R},{types})', setup+f'return Intersector.intersectRayOrientedBoundsFast(ray,{args});'
    for point in ('0,0,0','1,1,0','1,1,2','3,3,0','2,2,0','-1,-1,0','4,1,0'):
        yield f'isPointInTriangle({V},{V},{V},{V})', f'return Intersector.isPointInTriangle(new Vector3({point}),{TRI});'
    for x,z,d in ((1,6,-1),(1,1,-1),(8,6,-1),(1,-4,1),(1,-4,-1)):
        ray = f'var ray=new Ray(new Vector3({x},1,{z}),new Vector3(0,0,{d})); '
        packed = 'new float[]{0,0,0,4,0,0,0,4,0,0,0,3,4,0,3,0,4,3}'
        strided = 'new float[]{0,0,0,8,4,0,0,7,0,4,0,6,0,0,3,5,4,0,3,4,0,4,3,3}'
        yield from query('intersectRayTriangles', R+',float[]', ray, f'ray,{packed}')
        yield from query('intersectRayTriangles', R+',float[],short[],int', ray, f'ray,{strided},new short[]{{3,4,5,0,1,2}},4')
    for types,args in (('float[]','new float[]{1,2}'),('float[],short[],int','new float[]{1,2,3},new short[]{0},3')):
        yield f'intersectRayTriangles({R},{types},{V})', ('try { Intersector.intersectRayTriangles(new Ray(),'+args+',null); return false; } catch(RuntimeException ex) { return true; }')


def volumes():
    for offset in (-5,-2,0,1,2,3,5):
        axis = 'new Vector3[]{new Vector3(0,1,0),new Vector3(1,1,0),new Vector3(1,0,0)}'
        a = 'new Vector3[]{new Vector3(0,0,1),new Vector3(1,1,1)}'
        b = f'new Vector3[]{{new Vector3({offset},0,3),new Vector3({offset+2},1,0)}}'
        yield f'hasOverlap({V}[],{V}[],{V}[])', f'return Intersector.hasOverlap({axis},{a},{b});'
        setup = 'var f=new Frustum(); f.update(new Matrix4()); '+BOX
        mat = f'new Matrix4().setToTranslation({offset},0,0)'
        yield f'intersectFrustumBounds({F},{B})', setup+f'box.mul({mat}); return Intersector.intersectFrustumBounds(f,box);'
        yield f'intersectFrustumBounds({F},{O})', setup+f'return Intersector.intersectFrustumBounds(f,new OrientedBoundingBox(box,{mat}));'


def fixtures():
    yield from planes()
    yield from rays()
    yield from volumes()


def cases():
    for i,(method,_) in enumerate(fixtures()):
        yield OWNER, method, f'rayHit{i}()'


def helpers(language):
    for i,(_,body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object rayHit{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'new (?:float|short|Vector3)\[\]\{([^}]+)\}',r'[\1]',body)
            body = body.replace('var ','const ').replace('RuntimeException ex','ex')
            yield f'function rayHit{i}() {{ {body} }}\n'
