"""Scene2D constraint objects evaluated against the headless libGDX reference."""
import re

SCENE = 'com.badlogic.gdx.scenes.scene2d.'
ACTOR = SCENE + 'Actor'
VALUE = SCENE + 'ui.Value'
FIXED = VALUE + '$Fixed'
CELL = SCENE + 'ui.Cell'
IMPORTS = [(name, 'scene.c') for name in (ACTOR, VALUE, VALUE + '.Fixed')]
SIZES = tuple(a + b for a in ('min', 'pref', 'max') for b in ('Width', 'Height'))
EDGES = tuple(a + b for a in ('space', 'pad') for b in ('Top', 'Left', 'Bottom', 'Right'))


def values():
    actor = 'var a = new Actor(); a.setSize(35, 47); '
    for key in SIZES:
        yield VALUE, key, actor + f'return Value.{key}.get(a);'
        yield VALUE, 'get()', f'return Value.{key}.get();'
    yield VALUE, 'zero', 'return Value.zero == Fixed.valueOf(0) ? 1 : 0;'
    for axis in ('Width', 'Height'):
        method = 'percent' + axis
        context = actor + f'var v = Value.{method}(0.25f); '
        yield VALUE, method + '(float)', context + 'return v.get(a);'
        yield VALUE, f'get({ACTOR})', context + 'a.setSize(5, 7); return v.get(a);'
        bound = actor + f'var v = Value.{method}(0.375f, a); a.setSize(53, 79); '
        yield VALUE, f'{method}(float,{ACTOR})', bound + 'return v.get(new Actor());'
        yield VALUE, f'{method}(float,{ACTOR})', bound + 'return v.get();'
        yield VALUE, f'{method}(float,{ACTOR})', (f'try {{ Value.{method}(0.25f, null); return -1; }} '
                                                  'catch (Exception e) { return 7; }')
    for x in ('-11', '-10', '-7.25f', '-0.0f', '0', '9', '100', '101', '0.03125f', '123.456f'):
        yield FIXED, '<init>(float)', f'return new Fixed({x}).get();'
        yield FIXED, f'get({ACTOR})', actor + f'return new Fixed({x}).get(a);'
        yield FIXED, 'valueOf(float)', f'return Fixed.valueOf({x}) == Fixed.valueOf({x}) ? 1 : 0;'
        yield FIXED, 'toString()', f'return new Fixed({x}).toString();'


def constraints():
    start = 'var c = new Cell(); '
    yield CELL, '<init>()', start + 'return c.getAlign();'
    yield CELL, 'defaults()', 'return Cell.defaults() == Cell.defaults() ? 1 : 0;'
    yield CELL, 'defaults()', ('var d = Cell.defaults(); var old = d.getPadRightValue(); d.padRight(37); '
                               'var c = new Cell(); d.padRight(old); return c.getPadRight();')
    for key in SIZES + EDGES:
        getter = 'get' + key[0].upper() + key[1:]
        number = '-3.625f' if key.startswith('pad') else '3.625f'
        yield CELL, getter + '()', start + f'c.{key}({number}); return c.{getter}();'
        yield CELL, getter + 'Value()', start + f'var v = new Fixed(-8); c.{key}(v); return c.{getter}Value() == v ? 1 : 0;'
        yield CELL, key + '(float)', start + f'return c.{key}(7).{getter}Value() == Fixed.valueOf(7) ? 1 : 0;'
        yield CELL, f'{key}({VALUE})', start + f'return c.{key}(new Fixed(-3)).{getter}();'
        if key.startswith('space'):
            yield CELL, key + '(float)', start + f'c.{key}(9); try {{ c.{key}(-1); return -1; }} catch (Exception e) {{ return c.{getter}(); }}'
    groups = {'size': SIZES, 'width': SIZES[::2], 'height': SIZES[1::2], 'minSize': SIZES[:2],
              'prefSize': SIZES[2:4], 'maxSize': SIZES[4:], 'space': EDGES[:4], 'pad': EDGES[4:]}
    for name, keys in groups.items():
        for n in ((1,) if name in ('width', 'height') else (1, 4 if name in ('pad', 'space') else 2)):
            for kind in (VALUE, 'float'):
                params = ','.join(f'new Fixed({v})' if kind == VALUE else str(v) for v in range(7, 7 + n))
                signature = name + '(' + ','.join([kind] * n) + ')'
                for key in keys:
                    getter = 'get' + key[0].upper() + key[1:]
                    yield CELL, signature, start + f'return c.{name}({params}).{getter}();'
    yield CELL, f'width({VALUE})', (start + 'var a = new Actor(); a.setSize(12,16); c.width(Value.percentWidth(0.5f,a)); '
                                    'a.setWidth(64); return c.getPrefWidth();')
    yield CELL, f'size({VALUE},{VALUE})', (start + 'c.size(9); try { c.size(new Fixed(4), null); return -1; } '
                                           'catch (Exception e) { return c.getMinWidth(); }')
    for axis in ('X', 'Y'):
        yield CELL, f'getPad{axis}()', start + f'return c.pad(2,3,7,13).getPad{axis}();'
    yield CELL, 'space(float,float,float,float)', (start + 'c.space(9); try { c.space(1,2,3,-4); return -1; } '
                                                   'catch (Exception e) { return c.getSpaceTop(); }')
    yield CELL, 'reset()', (start + 'c.pad(5).size(1,2).grow().uniform().left().colspan(4); c.reset(); '
                            'return c.getUniformX() == null && c.getFillY() == 0 && c.getExpandX() == 0 '
                            '&& c.getPadX() == 0 && c.getMinWidthValue() == Value.minWidth ? c.getColspan() : -1;')


def flags():
    start = 'var c = new Cell(); '
    for name in ('fill', 'grow', 'expand', 'uniform'):
        calls = [(suffix + '()', suffix + '()') for suffix in ('', 'X', 'Y')]
        if name != 'grow':
            calls.extend([('(boolean,boolean)', '(true,false)'), ('(boolean,boolean)', '(false,true)')])
        if name in ('fill', 'uniform'):
            calls.append(('(boolean)', '(false)'))
        if name == 'fill':
            calls.append(('(float,float)', '(0.25f,0.75f)'))
        if name == 'expand':
            calls.append(('(int,int)', '(5,-3)'))
        for prop in (('Fill', 'Expand') if name == 'grow' else [name.capitalize()]):
            for axis in ('X', 'Y'):
                getter = f'get{prop}{axis}()'
                result = (f'var b = c.{getter}; return b == null ? -1 : b ? 1 : 0;' if name == 'uniform'
                          else f'return c.{getter};')
                yield CELL, getter, start + result
                for sig, args in calls:
                    yield CELL, name + sig, start + f'c.{name}{args}; ' + result
    for method, args in [('align(int)', 'align(18)'), ('center()', 'right().top().center()'),
                         ('top()', 'left().bottom().top()'), ('right()', 'left().top().right()'),
                         ('left()', 'right().bottom().left()'), ('bottom()', 'top().right().bottom()'),
                         ('getAlign()', 'align(0).left().top()')]:
        yield CELL, method, start + f'return c.{args}.getAlign();'
    yield CELL, 'colspan(int)', start + 'return c.colspan(4).getColspan();'
    yield CELL, 'getColspan()', start + 'return c.getColspan();'
    for name in ('X', 'Y', 'Width', 'Height'):
        getter = 'getActor' + name + '()'
        yield CELL, 'setActorBounds(float,float,float,float)', start + f'c.setActorBounds(-5,6,7,8); return c.{getter};'
        yield CELL, f'setActor{name}(float)', start + f'c.setActor{name}(-3.25f); return c.{getter};'
        yield CELL, getter, start + f'c.setActorBounds(3,7,15,19); c.reset(); return c.{getter};'


def fixtures():
    yield from values()
    yield from constraints()
    yield from flags()


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'layoutCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            if ', null)' in body:
                kind = 'Value' if 'c.size(' in body else 'Actor'
                body = f'{kind}[] empty = new {kind}[1]; ' + body.replace(', null)', ', empty[0])')
            body = body.replace('new Cell()', 'SceneCells.create()').replace('Cell.defaults()', 'SceneCells.defaults()')
            yield f'static Object layoutCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)')
            body = body.replace('Cell', 'LayoutCell').replace(', null)', ', null as any)')
            yield f'function layoutCase{i}() {{ {body} }}\n'


def java_import(directory):
    # The aggregate also imports TiledMapTileLayer.Cell.
    path = directory / 'probes/SceneCells.java'
    path.parent.mkdir(exist_ok=True)
    path.write_text('''package probes;
import com.badlogic.gdx.scenes.scene2d.ui.Cell;
public final class SceneCells {
    public static Cell create() { return new Cell(); }
    public static Cell defaults() { return Cell.defaults(); }
}
''')
    return 'import probes.SceneCells;\n'
