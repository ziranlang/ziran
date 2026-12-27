"""Point ordering, winding, source indices and reusable output collections."""
import re

MATH='com.badlogic.gdx.math.'
UTIL='com.badlogic.gdx.utils.'
LINE=MATH+'Bresenham2'
HULL=MATH+'ConvexHull'
EAR=MATH+'EarClippingTriangulator'
POINT=MATH+'GridPoint2'
FLOATS=UTIL+'FloatArray'
IMPORTS=[(name,'geometry.c') for name in (LINE,HULL,EAR,POINT)]
IMPORTS += [(UTIL+'Array','collections.c'),(UTIL+'ReflectionPool','collections.c'),
            (FLOATS,'arrays.c'),(UTIL+'reflect.ClassReflection','contracts.c')]
SQUARE='0,0,0,4,4,4,4,0'
SETS=('', '3,2', '4,3,1,2', '0,0,1,1,2,2,4,4', SQUARE, '0,0,4,0,4,4,0,4',
      '2,3,0,2,1,1,3,0,5,4,2,6', '0,0,3,0,3,3,2,1,1,3,0,3',
      '2,1,2,1,4,1,2,3,3,4,3,4,5,3', '-4,0,-4,7,0,3,1,-1,3,1,8,0',
      '0,0,5,0,5,6,4,6,4,1,2,1,2,6,0,6', '1,1,1,1,1,1,1,1')


def lines():
    setup='var raster=new Bresenham2(); '
    yield LINE,'<init>()',setup+'return raster.line(0,0,0,0).size;'
    yield LINE,'<init>()',setup+'return raster.line(0,0,1,2)!=new Bresenham2().line(0,0,1,2);'
    for x,y in [(0,0),(4,2),(2,4),(4,-2),(-4,2),(-2,-4),(-4,-2),(-2,4),(2,-4),
                (5,5),(-3,3),(7,0),(0,-7),(5,3),(-3,-5)]:
        args=f'2,-3,{x+2},{y-3}'
        objects=f'new GridPoint2(2,-3),new GridPoint2({x+2},{y-3})'
        for sig,params in [('int,int,int,int',args),(f'{POINT},{POINT}',objects)]:
            body=setup+'var a=raster.line('+params+'); '
            yield LINE,'line('+sig+')',body+'return a.size;'
            for i in range(max(abs(x),abs(y))+1):
                yield LINE,'line('+sig+')',body+f'return a.get({i}).toString();'
    for expr in ('a==b','a.size','last==b.first()','last.x','last.y','first==b.peek()','first.x','first.y'):
        yield LINE,'line(int,int,int,int)',setup+'var a=raster.line(0,0,4,2); var first=a.first(); var last=a.peek(); var b=raster.line(9,5,8,1); return '+expr+';'
    ext=(setup+'var pool=new ReflectionPool<GridPoint2>(GridPoint2.class); var out=new Array<GridPoint2>(); '
         'var first=new GridPoint2(9,11); out.add(first); pool.fill(2); var last=pool.obtain(); pool.free(last); '
         'var a=raster.line(4,7,2,4,pool,out); ')
    for expr in ('a==out','a.size','a.first()==first','a.get(1)==last','last.x','last.y','pool.getFree()',
                 'a.get(2).toString()','a.get(3).toString()','a.peek().toString()'):
        yield LINE,'line(int,int,int,int,'+UTIL+'Pool,'+UTIL+'Array)',ext+'return '+expr+';'


def polygons():
    for owner,method in ((EAR,'computeTriangles'),(HULL,'computePolygon'),(HULL,'computeIndices')):
        name=owner.split('.')[-1]
        setup='var shape=new '+name+'(); '
        for coords in SETS:
            n=len(coords.split(',')) if coords else 0
            for sig,arg in [('float[]','data'),(FLOATS,'new FloatArray(data)'),('float[],int,int',f'slice,2,{n}')]:
                data=('var slice=new float[]{-5,9,'+coords+(',' if coords else '')+'7,3}; ' if arg.startswith('slice') else
                      'var data=new float[]{'+coords+'}; ')
                flags=[''] if owner==EAR else [',false',',true'] if method=='computePolygon' else [',true,false',',false,false',',false,true']
                for extra in flags:
                    signature=method+'('+sig+',boolean'*extra.count(',')+')'
                    call=setup+data+'var out=shape.'+method+'('+arg+extra+'); '
                    yield owner,signature,call+'return out.toString();'
                    yield owner,signature,call+'return out.size;'
                    if n and sig==FLOATS:
                        yield owner,signature,call+'return data[0];'
        extra='' if owner==EAR else ',false' if method=='computePolygon' else ',false,true'
        call=setup+'var a=shape.'+method+'(new float[]{'+SQUARE+'}'+extra+'); '
        yield owner,'<init>()',call+'return a.toString();'
        reuse=call+'var b=shape.'+method+'(new float[]{5,3,0,1,4,6}'+extra+'); '
        for expr in ('a==b','a.size','a.toString()'):
            yield owner,method+'(float[]'+',boolean'*extra.count(',')+')',reuse+'return '+expr+';'
    yield HULL,'computeIndices(float[],int,int,boolean,boolean)',('try { new ConvexHull().computeIndices(new float[]{0,1},0,32768,false,true); return false; } '
                                                                'catch(IllegalArgumentException e) { return true; }')
    for expr in ('a.toString()','data[0]','data[2]','data[4]','data[6]'):
        yield HULL,'computeIndices(float[],boolean,boolean)',('var h=new ConvexHull(); var data=new float[]{7,1,3,8,4,2,-1,2}; '
             'var a=h.computePolygon(data,false); h.computeIndices(new float[]{2,1,0,1,3,2},false,false); return '+expr+';')


def fixtures():
    yield from lines()
    yield from polygons()


def type_checks():
    for owner in (LINE,HULL,EAR):
        yield owner,'@type','pointSet'+owner.split('.')[-1]+'Alias()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'pointSetCase{i}()'


def helpers(language):
    java=language=='java'
    for owner,_,expr in type_checks():
        name=owner.split('.')[-1]
        call={LINE:'line(0,0,2,3)',HULL:'computePolygon(new float[]{0,1,2,3},false)',EAR:'computeTriangles(new float[]{1,1,3,4,0,2})'}[owner]
        action=f'return alias.{call}==x.{call};'
        if java:
            yield f'static Object {expr} {{var x=new {name}(); Object a=x; Object b=new GridPoint2(); if(!(a instanceof {name}) || b instanceof {name})return false; {name} alias=({name})a; {action}}}\n'
        else:
            action=re.sub(r'new float\[\]\{([^}]*)\}',r'[\1]',action)
            yield f'function {expr} {{const x=new {name}(); const a:unknown=x; if(!ClassReflection.isInstance({name},a) || ClassReflection.isInstance({name},new GridPoint2()))return false; const alias=a as {name}; {action}}}\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if java:
            yield f'static Object pointSetCase{i}() {{ {body} }}\n'
        else:
            body=re.sub(r'new float\[\]\{([^}]*)\}',r'[\1]',body).replace('var ','const ')
            body=body.replace('const data=[];', 'const data:number[]=[];').replace('new Array<','new GdxArray<')
            body=body.replace('.class','').replace('IllegalArgumentException e','e')
            yield f'function pointSetCase{i}() {{ {body} }}\n'
