"""Bezier and spline control points, derivatives, distance and Path dispatch."""
import re

BASE = 'com.badlogic.gdx.math.'
BEZIER, CAT, BS, PATH, V = [BASE + name for name in ('Bezier','CatmullRomSpline','BSpline','Path','Vector')]
A = 'com.badlogic.gdx.utils.Array'
IMPORTS = [(name,'geometry.c') for name in (BEZIER,CAT,BS,PATH)]
IMPORTS += [(BASE+'Vector2','gdx.c'),(BASE+'Vector3','vector3.c'),(A,'collections.c')]
POINTS = ('var p = new Vector2[]{new Vector2(-1,3),new Vector2(0,1),new Vector2(2,4),'
          'new Vector2(4,1),new Vector2(5,-2),new Vector2(8,0)}; ')
OUT = 'var out = new Vector2(91,87); '
QUERY = 'new Vector2(2,3)'


def observed(owner, method, start, call):
    for key in ('a.x', 'a.y', 'a == out ? 1 : 0'):
        yield owner, method, start+OUT+f'var a = {call}; return {key};'


def paths(owner,start,typed=False):
    vec = 'java.lang.Object' if typed else V
    for t in ['0','0.25f','0.75f','1']:
        for name in ('valueAt','derivativeAt'):
            yield from observed(owner,f'{name}({vec},float)',start,f'c.{name}(out,{t})')
    for name in ('approximate','locate'):
        for point in ('p[0]',QUERY,'p[5]'):
            yield owner,f'{name}({vec})',start+f'return c.{name}({point});'
    for samples in [2,5,16]:
        yield owner,'approxLength(int)',start+f'return c.approxLength({samples});'


def bezier():
    yield BEZIER,'<init>()','return new Bezier<Vector2>().points.size;'
    for kind, size in [('linear',2),('quadratic',3),('cubic',4)]:
        for suffix in ('','_derivative'):
            name = kind+suffix
            for t in ('0','0.25f','1'):
                args = ','.join(f'p[{j}]' for j in range(size))
                method = name+'('+V+',float'+(','+V)*(size+1)+')'
                yield from observed(BEZIER,method,POINTS,f'Bezier.{name}(out,{t},{args},new Vector2())')
        start = POINTS+f'var c = new Bezier<Vector2>(p,1,{size}); '
        yield from paths(BEZIER,start)
        yield from paths(PATH,start.replace('var c', 'Path<Vector2> c'),True)
    for sig, extra,args in [(V+'[]','', 'new Vector2[]{p[0],p[1],p[2]}'),(V+'[],int,int','','p,1,4'),
                             (A+',int,int','var list = new Array<Vector2>(); list.addAll(p); ','list,2,3')]:
        for init in (True,False):
            method = ('<init>' if init else 'set')+'('+sig+')'
            start = POINTS+extra+'var c = new Bezier<Vector2>' + ('' if init else '(); c.set')+f'({args}); '
            for expr in ('c.points.size','c.points.first().x','c.points.peek().y','c.valueAt(new Vector2(),0.25f).y'):
                yield BEZIER,method,start+'return '+expr+';'
            yield BEZIER,'points',start+'c.points.first().x = 31; return c.valueAt(new Vector2(),0).x;'
    for expr in ('x','y','z'):
        yield BEZIER, 'valueAt('+V+',float)', ('var c = new Bezier<Vector3>(new Vector3(1,2,3),new Vector3(3,0,-1)); '
                                                 f'return c.valueAt(new Vector3(),0.25f).{expr};')


def splines(owner):
    name = owner.split('.')[-1]
    degree = '3,' if owner == BS else ''
    degree_type = 'int,' if degree else ''
    sig = V+'[],'+degree_type+'boolean'
    yield owner,'<init>()',f'return new {name}<Vector2>().spanCount;'
    for closed in ('false','true'):
        args = f'p,{degree}{closed}'
        start = POINTS+f'var c = new {name}<Vector2>({args}); '
        for field in ('controlPoints[2].x','continuous','spanCount'):
            yield owner, re.split(r'[.\[]',field)[0], start+f'return c.{field};'
        if owner == BS:
            for field in ('degree','knots.size','knots.first().x','knots.peek().y'):
                yield owner, field.split('.')[0], start+f'return c.{field};'
        for method, init in [('<init>',start), ('set',POINTS+f'var c = new {name}<Vector2>(); c.set({args}); ')]:
            for expr in ('c.spanCount','c.controlPoints == p ? 1 : 0','c.valueAt(new Vector2(),0.5f).x'):
                yield owner,method+'('+sig+')',init+'return '+expr+';'
        yield from paths(owner,start)
        yield from paths(PATH,start.replace('var c', 'Path<Vector2> c'),True)
        for meth in ('valueAt','derivativeAt'):
            yield from observed(owner,meth+'('+V+',int,float)',start,f'c.{meth}(out,1,0.25f)')
        for meth,types,extra in [('nearest','',''),('nearest',',int,int',',-1,2'),
                                 ('approximate',',int',',1'),('approximate',',int,int',',-1,2')]:
            for point in (QUERY,'p[5]'):
                yield owner,meth+'('+V+types+')',start+f'return c.{meth}({point}{extra});'
        for method in (['calculate','derivative']+(['cubic','cubic_derivative'] if owner == BS else [])):
            cubic = method.startswith('cubic')
            for types,values in [('float','0.25f'),('int,float','1,0.25f')]:
                params = V+','+types+','+V+'[],'+('' if cubic else degree_type)+'boolean,'+V
                call = f'{name}.{method}(out,{values},p,'+('' if cubic else degree)+closed+',new Vector2())'
                yield from observed(owner,f'{method}({params})',POINTS,call)


def fixtures():
    yield from bezier()
    yield from splines(CAT)
    yield from splines(BS)


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner, method, f'curveCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object curveCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('Path<Vector2> c = ', 'const c: Path<Vector2> = ').replace('var ', 'const ')
            body = re.sub(r'new Vector2\[\]\{([^}]*)\}',r'[\1]',body).replace('const p = [','const p: Vector2[] = [')
            body = re.sub(r'(?<=\d)f\b','',body).replace('new Array<','new GdxArray<')
            yield f'function curveCase{i}() {{ {body} }}\n'
