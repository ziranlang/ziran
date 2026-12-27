"""Type tests exercise typed aliases, foreign objects and fresh instances."""
import re
from interpolation_cases import DIRECTIONS, FAMILIES

MATH='com.badlogic.gdx.math.'
GRAPHICS='com.badlogic.gdx.graphics.'
REFLECT='com.badlogic.gdx.utils.reflect.ClassReflection'
CLASSES={
    'gdx.c': ('Vector2','Rectangle','Polygon','Polyline'),
    'geometry.c': ('Circle','Ellipse','GridPoint2','GridPoint3','Bezier','CatmullRomSpline','BSpline'),
    'vector3.c': ('Vector3','Vector4','Frustum','Plane','Ray','Sphere','Segment','BoundingBox',
                  'OrientedBoundingBox','OrthographicCamera','PerspectiveCamera'),
    'math.c': ('Matrix3','Matrix4','Affine2','Quaternion','WindowedMean','FloatCounter',
               'RandomXS128','CumulativeDistribution','Interpolation'),
    'color.c': ('Color',),
}
COLLISION={'Sphere','Segment','Ray','BoundingBox','OrientedBoundingBox'}
NAMES={name:(GRAPHICS if name.endswith('Camera') or name=='Color' else
             MATH+'collision.' if name in COLLISION else MATH)+name
       for names in CLASSES.values() for name in names}
IMPORTS=[(NAMES[n],module) for module,names in CLASSES.items() for n in names]
IMPORTS.append((REFLECT,'contracts.c'))
for family in FAMILIES:
    for suffix in DIRECTIONS:
        name=family+suffix
        NAMES[name]=MATH+'Interpolation$'+name
        IMPORTS.append((NAMES[name].replace('$','.'),'math.c'))


def operations():
    for name in ('Vector2','Vector3','Vector4','GridPoint2','GridPoint3','Rectangle','Circle','Ellipse','Quaternion'):
        yield name,'', 'alias.x=seed; return value.x;'
    for name in ('Polygon','Polyline'):
        yield name,'', 'alias.setPosition(seed,4); return value.getX();'
    for name in ('Matrix3','Matrix4'):
        yield name,'', 'alias.val[1]=seed; return value.val[1];'
    yield 'Affine2','', 'alias.m01=seed; return value.m01;'
    yield 'Color','', 'alias.r=seed; return value.r;'
    yield 'WindowedMean','3', 'alias.addValue(seed); return value.getLatest();'
    yield 'FloatCounter','3', 'alias.put(seed); return value.latest;'
    yield 'RandomXS128','28', 'alias.setSeed(seed); return value.nextInt(77);'
    yield 'CumulativeDistribution','', 'alias.add("x",seed); return value.getInterval(0);'
    yield 'Frustum','', 'alias.planes[0].d=seed; return value.planes[0].d;'
    yield 'Plane','', 'alias.d=seed; return value.d;'
    yield 'BoundingBox','', 'alias.ext(seed,2,3); return value.max.x;'
    yield 'OrientedBoundingBox','', 'alias.getBounds().min.y=seed; return value.getBounds().min.y;'
    yield 'Segment','0,1,2,3,4,5', 'alias.a.z=seed; return value.a.z;'
    yield 'Sphere','new Vector3(),5', 'alias.center.y=seed; return value.center.y;'
    yield 'Ray','', 'alias.origin.x=seed; return value.origin.x;'
    for name in ('OrthographicCamera','PerspectiveCamera'):
        yield name,'', 'alias.position.y=seed; return value.position.y;'
    yield 'Bezier','', 'alias.points.add(new Vector2(seed,1)); return value.points.get(0).x;'
    for name in ('BSpline','CatmullRomSpline'):
        yield name,'', 'alias.spanCount=seed; return value.spanCount;'
    yield 'Interpolation',None, 'return alias.apply(1,seed,0.25f);'
    for family,(_,args) in FAMILIES.items():
        for suffix in DIRECTIONS:
            yield family+suffix,args, 'return alias.apply(1,seed,0.25f);'


def reflection():
    for name,args,_ in operations():
        yield 'getSimpleName(java.lang.Class)', f'return ClassReflection.getSimpleName({name}.class);'
        if args=='':
            yield 'newInstance(java.lang.Class)', (f'try {{var x=ClassReflection.newInstance({name}.class); '
                f'var y=ClassReflection.newInstance({name}.class); return x!=y && ClassReflection.isInstance({name}.class,x);}} '
                'catch(Exception e){return false;}')
    for name in ('Pow','Exp','Elastic','Swing','Bounce'):
        for suffix in DIRECTIONS:
            for parent in ('Interpolation',name,name+'Out'):
                yield 'isAssignableFrom(java.lang.Class,java.lang.Class)',f'return ClassReflection.isAssignableFrom({parent}.class,{name}{suffix}.class);'
    for item in ('linear','pow2In','exp10Out','bounce','bounceIn','swingOut','elasticIn'):
        for name in ('Interpolation','Pow','PowIn','BounceOut','Exp','Swing','Elastic'):
            yield 'isInstance(java.lang.Class,java.lang.Object)',f'return ClassReflection.isInstance({name}.class,Interpolation.{item});'


def type_checks():
    for name,args,_ in operations():
        for seed in (2,7):
            yield NAMES[name],'@type',f'mathIdentity{name}({seed})'


def cases():
    yield from type_checks()
    for i,(method,_) in enumerate(reflection()):
        yield REFLECT,method,f'mathReflect{i}()'


def helpers(language):
    java=language=='java'
    for name,args,action in operations():
        param=('<Vector2>' if name in ('Bezier','CatmullRomSpline','BSpline') else
               ('<Object>' if java else '<unknown>') if name=='CumulativeDistribution' else '')
        ctor='Interpolation.linear' if args is None else f'new {name}{param}({args})'
        foreign='new Vector2()' if name=='Color' else 'new Color()'
        if java:
            yield (f'static Object mathIdentity{name}(int seed) {{ {name}{param} value={ctor}; Object wide=value; '
                   f'Object foreign={foreign}; if(!(wide instanceof {name}) || foreign instanceof {name})return "wrong class"; '
                   f'{name}{param} alias=({name}{param})wide; {action} }}\n')
        else:
            body=(f'const value={ctor}; const wide:unknown=value; if(!ClassReflection.isInstance({name},wide) || '
                  f'ClassReflection.isInstance({name},{foreign}))return "wrong class"; const alias=wide as {name}{param}; {action}')
            body=re.sub(r'(?<=\d)f\b','',body)
            yield f'function mathIdentity{name}(seed:number) {{ {body} }}\n'
    for i,(_,body) in enumerate(reflection()):
        if java:yield f'static Object mathReflect{i}() {{ {body} }}\n'
        else:
            body=body.replace('.class','').replace('var ','const ').replace('catch(Exception e)','catch(e)')
            yield f'function mathReflect{i}() {{ {body} }}\n'
