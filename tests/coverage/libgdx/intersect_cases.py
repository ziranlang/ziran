"""Point, segment, polygon and overlap tests against libGDX Intersector."""
import re

MATH = 'com.badlogic.gdx.math.'
OWNER = MATH + 'Intersector'
V, R, C, P = (MATH + name for name in ('Vector2', 'Rectangle', 'Circle', 'Polygon'))
ARRAY = 'com.badlogic.gdx.utils.Array'
IMPORTS = [(OWNER, 'geometry.c'), (C, 'geometry.c'), (R, 'gdx.c'), (V, 'gdx.c'), (P, 'gdx.c'), (ARRAY, 'collections.c')]
OUT = 'var out=new Vector2(99,-70); '


def forms(*points):
    yield ','.join([V]*len(points)), ','.join(f'new Vector2({x},{y})' for x,y in points)
    yield ','.join(['float']*(2*len(points))), ','.join(f'{x},{y}' for x,y in points)


def points():
    for a,b,p in [((0,0),(4,0),(2,1)), ((2,-1),(5,3),(0,-5)), ((0,4),(3,0),(5,0)),
                  ((1,1),(1,1),(4,5)), ((2,2),(6,-1),(2,2)), ((1,2),(5,2),(3,-1)),
                  ((1,1),(5,3),(3,2)), ((-3,2),(4,-1),(1,3))]:
        for types,args in forms(a,b,p):
            for key in ('distanceSegmentPoint', 'pointLineSide'):
                yield f'{key}({types})', f'return Intersector.{key}({args});'
            for expr in ('out.x','out.y','result==out'):
                yield f'nearestSegmentPoint({types},{V})', OUT+f'var result=Intersector.nearestSegmentPoint({args},out); return {expr};'
            if types.startswith('float'):
                yield f'distanceLinePoint({types})', f'return Intersector.distanceLinePoint({args});'
            else:
                for squared in (0,1,9):
                    yield f'intersectSegmentCircle({types},float)', f'return Intersector.intersectSegmentCircle({args},{squared});'
    for p in ((0,0),(2,0),(1,1),(4,2),(3,3),(0,1),(1,-1),(4,0)):
        for b,c in (((4,0),(0,4)),((0,4),(4,0))):
            for types,args in forms(p,(0,0),b,c):
                yield f'isPointInTriangle({types})', f'return Intersector.isPointInTriangle({args});'
        values='0,0,4,0,4,4,2,2,0,4'
        yield 'isPointInPolygon(float[],int,int,float,float)', f'return Intersector.isPointInPolygon(new float[]{{100,100,{values},8,2}},2,10,{p[0]},{p[1]});'
        setup='var polygon=new Array<Vector2>(); '+''.join(f'polygon.add(new Vector2({x},{y})); ' for x,y in ((0,0),(4,0),(4,4),(2,2),(0,4)))
        yield f'isPointInPolygon({ARRAY},{V})', setup+f'return Intersector.isPointInPolygon(polygon,new Vector2({p[0]},{p[1]}));'


def lines():
    segments = [((0,0),(4,4),(0,4),(4,0)), ((0,0),(3,0),(3,0),(4,1)),
                ((1,2),(5,2),(1,3),(5,3)), ((1,2),(5,2),(6,4),(6,-1)),
                ((2,-1),(2,1),(3,0),(6,0)), ((-3,2),(5,-1),(0,3),(-2,0)),
                ((1,1),(1,1),(1,0),(1,4)), ((0,1),(1,2),(2,3),(3,4))]
    for row in segments:
        for types,args in forms(*row):
            if types.startswith(V):
                yield f'intersectRayRay({types})', f'return Intersector.intersectRayRay({args});'
            for method in ('intersectSegments','intersectLines'):
                sig = f'{method}({types},{V})'
                yield sig, f'return Intersector.{method}({args},null);'
                for field in ('x','y'):
                    yield sig, OUT+f'Intersector.{method}({args},out); return out.{field};'
    for a,b in [((0,0),(3,2)), ((1,1),(1,1)), ((-4,0),(4,0)), ((6,4),(6,-1)),
                ((0,1),(0,3)), ((-5,8),(7,8)), ((0,0),(0,8)), ((-3,0),(0,1))]:
        for types,args in forms(a,b):
            yield f'intersectSegmentRectangle({types},{R})', f'return Intersector.intersectSegmentRectangle({args},new Rectangle(-1,0,5,4));'
            if types.startswith(V):
                setup = 'var p=new Polygon(new float[]{0,0,5,0,5,4,0,4}); p.setPosition(-1,0); '
                for key in ('intersectLinePolygon','intersectSegmentPolygon'):
                    yield f'{key}({types},{P})', setup+f'return Intersector.{key}({args},p);'


def overlaps():
    for x,y in ((1,1),(-1,2),(4,1),(5,3),(6,4),(0,0),(3,-2)):
        start = f'var r=new Rectangle(0,0,4,3); var b=new Rectangle({x},{y},2,2); '
        yield f'overlaps({R},{R})', start+'return Intersector.overlaps(r,b);'
        yield f'overlaps({C},{C})', f'return Intersector.overlaps(new Circle(1,1,2),new Circle({x},{y},1));'
        yield f'overlaps({C},{R})', start+f'return Intersector.overlaps(new Circle({x},{y},1),r);'
        for result in ('hit','out.x','out.y','out.width','out.height'):
            yield f'intersectRectangles({R},{R},{R})', start+'var out=new Rectangle(9,8,7,6); var hit=Intersector.intersectRectangles(r,b,out); return '+result+';'


def fixtures():
    for group in (points,lines,overlaps):
        for method, body in group():
            yield OWNER, method, body


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner, method, f'intersectionCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object intersectionCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'new float\[\]\{([^}]+)\}',r'[\1]',body)
            body = body.replace('var ','const ').replace('new Array<Vector2>()','new GdxArray<Vector2>()')
            yield f'function intersectionCase{i}() {{ {body} }}\n'
