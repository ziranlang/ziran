"""Intersector polygon clipping, separation vectors and reusable split buffers."""
import re
from intersect_cases import OWNER, V, C, P
from ray_cases import V as V3, P as PLANE, R, B, O, M, query

MTV = OWNER+'$MinimumTranslationVector'
SPLIT = OWNER+'$SplitTriangle'
FLOATS = 'com.badlogic.gdx.utils.FloatArray'
REFLECT = 'com.badlogic.gdx.utils.reflect.ClassReflection'
IMPORTS = [(name.replace('$','.'),'geometry.c') for name in (MTV,SPLIT,OWNER,C)]
IMPORTS += [(P,'gdx.c'),(V,'gdx.c'),(FLOATS,'arrays.c'),(REFLECT,'contracts.c')]
IMPORTS += [(name,'vector3.c') for name in (V3,PLANE,R,B,O)] + [(M,'math.c')]
RECT = '0,0,0,4,6,4,6,0'
MOTION = 'var v=new MinimumTranslationVector(); v.depth=70; var n=v.normal; n.set(4,5); '


def separation(signature,setup,method,args):
    call = f'Intersector.{method}({args},'
    yield OWNER,signature,setup+f'return {call}null);'
    for expr in ('hit','n==v.normal','v.depth','n.x','n.y'):
        yield OWNER,signature,setup+MOTION+f'var hit={call}v); return {expr};'


def polygons():
    for coords in ('2,1,2,3,4,3,4,1','5,2,5,8,9,8,9,2','6,0,6,4,8,4,8,0',
                   '9,9,10,10,11,9','-1,-1,-1,7,9,7,9,-1','2,-1,1,5,7,1',RECT):
        arrays = f'var a=new float[]{{{RECT}}}; var b=new float[]{{{coords}}}; '
        pair = arrays+'var p=new Polygon(a); var q=new Polygon(b); '
        yield OWNER,f'overlapConvexPolygons({P},{P})',pair+'return Intersector.overlapConvexPolygons(p,q);'
        yield from separation(f'overlapConvexPolygons({P},{P},{MTV})',pair+'p.setPosition(1,0); ','overlapConvexPolygons','p,q')
        yield from separation(f'overlapConvexPolygons(float[],float[],{MTV})',arrays,'overlapConvexPolygons','a,b')
        slices = f'var a=new float[]{{-2,4,{RECT},7,9}}; var b=new float[]{{2,3,{coords},9,2}}; '
        yield from separation(f'overlapConvexPolygons(float[],int,int,float[],int,int,{MTV})',slices,'overlapConvexPolygons',f'a,2,8,b,2,{len(coords.split(","))}')
        floats = arrays+'var p=new FloatArray(); p.addAll(a); var q=new FloatArray(); q.addAll(b); '
        for method in ('intersectPolygonEdges','intersectPolygons'):
            yield OWNER,f'{method}({FLOATS},{FLOATS})',floats+f'return Intersector.{method}(p,q);'
        signature=f'intersectPolygons({P},{P},{P})'
        yield OWNER,signature,pair+'return Intersector.intersectPolygons(p,q,null);'
        for expr in ('hit','vertices==out.getVertices()','out.getX()','out.getScaleY()','out.getVertexCount()',
                     'out.area()','out.getVertices()[0]','out.getVertices()[1]','out.getVertices()[4]','out.getVertices()[5]'):
            yield OWNER,signature,pair+f'var out=new Polygon(new float[]{{{RECT}}}); out.setPosition(5,6); out.setScale(2,3); var vertices=out.getVertices(); var hit=Intersector.intersectPolygons(p,q,out); return {expr};'
    for a,b,c in (('0,0','4,0','2,0,2'),('1,1','1,1','1,1,4'),('1,2','3,4','-3,-4,1'),
                  ('0,1','2,1','5,1,2'),('-4,0','4,0','0,2,2'),('0,0','3,4','2,3,2')):
        yield from separation(f'intersectSegmentCircle({V},{V},{C},{MTV})','','intersectSegmentCircle',f'new Vector2({a}),new Vector2({b}),new Circle({c})')
    for key,expr in (('<init>()','v.depth'),('<init>()','v.normal.len2()'),('normal','v.normal.x'),('depth','v.depth')):
        setup='var v=new MinimumTranslationVector(); ' if key.startswith('<') else MOTION
        yield MTV,key,setup+'return '+expr+';'


def splits():
    setup='var s=new SplitTriangle(4); var p=new Plane(new Vector3(1,0,0),0); '
    first='Intersector.splitTriangle(new float[]{-2,0,0,10,2,4,0,20,2,0,2,30},p,s); '
    for field in ('front','back','numFront','numBack','total'):
        expr=field+('[3]' if field in ('front','back') else '')
        yield SPLIT,field,setup+first+'return s.'+expr+';'
    for stride in (3,4,7):
        for expr in ('front.length','back.length','total','front[4]'):
            yield SPLIT,'<init>(int)',f'var s=new SplitTriangle({stride}); return s.{expr};'
    for vertices in ('-2,0,0,10,2,4,0,20,2,0,2,30','2,0,0,10,-2,4,0,20,-2,0,2,30',
                     '1,3,0,9,0,4,0,8,2,1,1,7','-1,3,0,9,-4,4,0,8,-2,1,1,7',
                     '0,3,0,9,-1,4,0,8,2,1,1,7','-2,0,1,8,4,0,1,6,-4,2,0,4'):
        call=setup+first+'var front=s.front; var back=s.back; Intersector.splitTriangle(new float[]{'+vertices+'},p,s); '
        for expr in ('front==s.front','back==s.back','s.numFront','s.numBack','s.total',
                     *(f'{name}[{i}]' for name in ('front','back') for i in range(24))):
            yield OWNER,f'splitTriangle(float[],{PLANE},{SPLIT})',call+'return '+expr+';'
        yield SPLIT,'toString()',call+'return s.toString();'


def list_triangles():
    points = ','.join(f'new Vector3({x},{y},{z})' for z in (0,3) for x,y in ((0,0),(4,0),(0,4)))
    for x,z,d in ((1,6,-1),(1,1,-1),(8,6,-1),(1,-4,1),(1,-4,-1)):
        setup = f'var ray=new Ray(new Vector3({x},1,{z}),new Vector3(0,0,{d})); '
        for method,body in query('intersectRayTriangles', R+',java.util.List', setup, f'ray,java.util.List.of({points})'):
            yield OWNER,method,body


def bounds():
    for points in ('new Vector3(2,3,4)', 'new Vector3(4,3,2),new Vector3(-5,-1,3),new Vector3(1,8,7)'):
        setup=f'var box=new BoundingBox(); var alias=box.set(java.util.List.of({points})); '
        for expr in ('alias==box','box.min.x','box.min.y','box.min.z','box.max.x','box.max.y','box.max.z','box.getHeight()'):
            yield B,'set(java.util.List)',setup+'return '+expr+';'
    for transform in ('idt()', 'setToTranslation(1,0,0)', 'setToTranslation(1,2,3)',
                      'setToTranslation(-3,0,0)', 'setToRotation(0,0,1,45)', 'setToScaling(4,2,1)'):
        setup=('var outer=new BoundingBox(new Vector3(-2,-3,-4),new Vector3(2,3,4)); '
               'var inner=new BoundingBox(new Vector3(-1,-2,-1),new Vector3(1,2,1)); '
               f'var obb=new OrientedBoundingBox(inner,new Matrix4().{transform}); ')
        yield B,f'contains({O})',setup+'return outer.contains(obb);'


def fixtures():
    yield from polygons()
    yield from splits()
    yield from list_triangles()
    yield from bounds()


def type_checks():
    yield MTV,'@type','translationAlias()'
    yield SPLIT,'@type','splitAlias()'
    yield OWNER,'@type','intersectorAccess()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'clipCase{i}()'


def helpers(language):
    java=language=='java'
    for name,expr,ctor,action in [('MinimumTranslationVector','translationAlias','()', 'alias.normal.y=6; return x.normal.y;'),
                                  ('SplitTriangle','splitAlias','(3)', 'alias.back[4]=7; return x.back[4];')]:
        if java:
            yield f'static Object {expr}() {{var x=new {name}{ctor}; Object a=x; Object b=new Vector3(); if(!(a instanceof {name}) || b instanceof {name})return -1; {name} alias=({name})a; {action}}}\n'
        else:
            yield f'function {expr}() {{const x=new {name}{ctor}; const a:unknown=x; if(!ClassReflection.isInstance({name},a) || ClassReflection.isInstance({name},new Vector3()))return -1; const alias=a as {name}; {action}}}\n'
    check=('if(!ClassReflection.isAssignableFrom(Intersector.class,Intersector.class) || ClassReflection.isAssignableFrom(Intersector.class,SplitTriangle.class) || ClassReflection.isInstance(Intersector.class,new SplitTriangle(3)))return false; '
           'try { ClassReflection.newInstance(Intersector.class); return false; } catch(Exception e) { return Intersector.pointLineSide(0,0,1,0,1,1)==1; }')
    if java:
        yield 'static Object intersectorAccess() {'+check+'}\n'
    else:
        yield 'function intersectorAccess() {'+check.replace('.class','').replace('Exception e','e')+'}\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if java:
            yield f'static Object clipCase{i}() {{ {body} }}\n'
        else:
            body=re.sub(r'new float\[\]\{([^}]+)\}',r'[\1]',body).replace('var ','const ')
            body=re.sub(r'java\.util\.List\.of\((new Vector3.*?\))\)',r'[\1]',body)
            yield f'function clipCase{i}() {{ {body} }}\n'
