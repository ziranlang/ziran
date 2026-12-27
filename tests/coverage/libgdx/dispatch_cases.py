"""Call the public interfaces through typed references backed by real objects."""
import re

MATH = 'com.badlogic.gdx.math.'
SCENE = 'com.badlogic.gdx.scenes.scene2d.'
VECTOR = MATH + 'Vector'
LAYOUT = SCENE + 'utils.Layout'
DRAWABLE = SCENE + 'utils.Drawable'
IMPORTS = [(VECTOR, 'gdx.c'), (MATH + 'Vector2', 'gdx.c'), (MATH + 'Vector3','vector3.c'),
           (MATH + 'Interpolation','math.c'), (MATH + 'MathUtils','math.c'),
           (DRAWABLE, 'records.c'), (SCENE + 'utils.BaseDrawable','records.c'),
           (LAYOUT, 'scene.c'), (SCENE + 'Actor','scene.c'), (SCENE + 'ui.Container','scene.c'),
           (SCENE + 'ui.WidgetGroup','scene.c')]


def vector_calls():
    for name in ('len', 'len2'):
        yield name+'()', name+'()', 'number'
    for name in ('dot','dst','dst2'):
        yield f'{name}({VECTOR})', name+'(b)', 'number'
    for name in ('isUnit', 'isZero'):
        yield name+'()', name+'()', 'boolean'
        yield name+'(float)', name+'(0.1f)', 'boolean'
    for name in ('isCollinear', 'isCollinearOpposite', 'isOnLine', 'isPerpendicular',
                 'hasSameDirection', 'hasOppositeDirection', 'epsilonEquals'):
        if name != 'epsilonEquals':
            yield f'{name}({VECTOR})', name+'(b)', 'boolean'
        if not name.startswith('has'):
            yield f'{name}({VECTOR},float)', name+'(b,0.1f)', 'boolean'
    for name in ('cpy', 'nor', 'setZero', 'setToRandomDirection'):
        yield name+'()', name+'()', 'vector'
    for name in ('add', 'sub', 'scl', 'set'):
        yield f'{name}({VECTOR})', name+'(b)', 'vector'
    for name in ('scl', 'limit', 'limit2', 'setLength', 'setLength2'):
        yield name+'(float)', name+'(2.25f)', 'vector'
    for name in ('mulAdd','lerp'):
        yield f'{name}({VECTOR},float)', name+'(b,0.25f)', 'vector'
    yield 'clamp(float,float)', 'clamp(1,3)', 'vector'
    yield f'mulAdd({VECTOR},{VECTOR})', 'mulAdd(b,b)', 'vector'
    yield f'interpolate({VECTOR},float,{MATH}Interpolation)', 'interpolate(b,0.25f,Interpolation.smooth)', 'vector'


def vectors():
    for dim in (2, 3):
        typ = 'Vector'+str(dim)
        for left, right in [((3,4,5), (-4,3,0)), ((1,0,0), (-2,0,0)), ((0,0,0), (1,2,3))]:
            x = ','.join(map(str, left[:dim]))
            y = ','.join(map(str, right[:dim]))
            setup = f'var a = new {typ}({x}); Vector<{typ}> v = a; var b = new {typ}({y}); '
            for sig, call, kind in vector_calls():
                if kind == 'vector':
                    seed = 'MathUtils.random.setSeed(37); ' if call.startswith('setToRandom') else ''
                    state = setup + seed + f'var result = v.{call}; '
                    for check in ('result == a ? 1 : 0', *('result.'+c for c in 'xyz'[:dim])):
                        yield VECTOR, sig, state + f'return {check};'
                else:
                    check = ' ? 1 : 0' if kind == 'boolean' else ''
                    yield VECTOR, sig, setup + f'return v.{call}{check};'


def drawables():
    start = 'var base = new BaseDrawable(); Drawable d = base; '
    fields = ('TopHeight','LeftWidth','BottomHeight','RightWidth','MinWidth','MinHeight')
    for name in fields:
        for value in ('-1.5f','19'):
            state = start + f'd.set{name}({value}); '
            yield DRAWABLE, f'set{name}(float)', state + f'return base.get{name}();'
            yield DRAWABLE, f'get{name}()', state + f'return d.get{name}();'
    for typ, args in [('float','6'), ('float,float,float,float','2,4,8,16'), (DRAWABLE,'other')]:
        source = 'var other = new BaseDrawable(); other.setPadding(9,8,7,6); ' if args == 'other' else ''
        for name in fields[:4]:
            yield DRAWABLE, f'setPadding({typ})', start + source + f'd.setPadding({args}); return d.get{name}();'
    for name in fields[4:]:
        yield DRAWABLE, 'setMinSize(float,float)', start + f'd.setMinSize(17,21); return d.get{name}();'


def layouts():
    setup = ('var actor = new Actor(); actor.setSize(20,30); var box = new Container(actor); '
             'box.pad(3,5,7,9); box.setSize(53,61); Layout layout = box; ')
    for limit in ('Min','Pref','Max'):
        for axis in ('Width','Height'):
            call = 'get'+limit+axis+'()'
            yield LAYOUT, call, setup + 'box.' + limit.lower() + 'Size(12,18); return layout.' + call + ';'
    for axis in ('Width','Height'):
        yield LAYOUT, 'pack()', setup + f'layout.pack(); return box.get{axis}();'
        yield LAYOUT, 'layout()', setup + f'box.fill(); layout.layout(); return actor.get{axis}();'
    yield LAYOUT, 'validate()', setup + 'layout.validate(); return box.needsLayout() ? 1 : 0;'
    yield LAYOUT, 'invalidate()', setup + 'box.validate(); layout.invalidate(); return box.needsLayout() ? 1 : 0;'
    parent = setup + 'var group = new WidgetGroup(); group.setSize(91,83); group.addActor(box); group.validate(); box.validate(); '
    yield LAYOUT, 'invalidateHierarchy()', parent + 'layout.invalidateHierarchy(); return group.needsLayout() ? 1 : 0;'
    for flag in ('true', 'false'):
        yield LAYOUT, 'setFillParent(boolean)', parent + f'layout.setFillParent({flag}); box.validate(); return box.getWidth();'
        yield LAYOUT, 'setLayoutEnabled(boolean)', parent + f'layout.setLayoutEnabled({flag}); box.invalidate(); box.validate(); return box.needsLayout() ? 1 : 0;'


def fixtures():
    yield from vectors()
    yield from drawables()
    yield from layouts()


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'dispatchCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object dispatchCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(Vector<Vector[23]>|Drawable|Layout) (\w+) = ', r'const \2: \1 = ', body)
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ')
            yield f'function dispatchCase{i}() {{ {body} }}\n'
