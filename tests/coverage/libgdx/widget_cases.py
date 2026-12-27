"""Widget layout invalidation, parent sizes and child ownership."""
import re

SCENE = 'com.badlogic.gdx.scenes.scene2d.'
UI = SCENE + 'ui.'
ACTOR = SCENE + 'Actor'
GROUP = SCENE + 'Group'
WIDGET = UI + 'Widget'
WIDGET_GROUP = UI + 'WidgetGroup'
CONTAINER = UI + 'Container'
DRAWABLE = SCENE + 'utils.Drawable'
VALUE = UI + 'Value'
RECTANGLE = 'com.badlogic.gdx.math.Rectangle'
IMPORTS = [(name, 'scene.c') for name in (ACTOR, GROUP, WIDGET, WIDGET_GROUP, CONTAINER,
                                          UI + 'HorizontalGroup', UI + 'VerticalGroup', VALUE, VALUE + '.Fixed')]
IMPORTS.extend([(SCENE + 'utils.BaseDrawable', 'records.c'), (RECTANGLE, 'gdx.c')])


def widget_cases():
    for owner in (WIDGET, WIDGET_GROUP):
        new = 'var a = new ' + owner.split('.')[-1] + '(); '
        start = new + 'a.setBounds(6,7,20,40); '
        clean = start + 'a.validate(); '
        yield owner, '<init>()', new + 'return a.needsLayout() ? 1 : 0;'
        yield owner, 'needsLayout()', clean + 'return a.needsLayout() ? 1 : 0;'
        for prop in ('Min', 'Pref', 'Max'):
            for axis in ('Width', 'Height'):
                method = 'get' + prop + axis + '()'
                yield owner, method, start + f'return a.{method};'
        yield owner, 'invalidate()', clean + 'a.invalidate(); return a.needsLayout() ? 1 : 0;'
        yield owner, 'validate()', start + 'a.validate(); return a.needsLayout() ? 1 : 0;'
        for change in ('setWidth(20)', 'setWidth(12)', 'setHeight(30)', 'setBounds(3,5,20,40)',
                       'setBounds(6,7,9,10)', 'sizeBy(1,2)', 'sizeBy(0)', 'setSize(20,40)', 'setSize(2,4)'):
            yield owner, 'needsLayout()', clean + f'a.{change}; return a.needsLayout() ? 1 : 0;'
        for method in ('getX', 'getY', 'getWidth', 'getHeight'):
            yield owner, 'pack()', start + f'a.pack(); return a.{method}();'
        parent = clean + 'var p = new WidgetGroup(); p.setSize(89,47); p.addActor(a); p.validate(); '
        for enabled in ('true', 'false'):
            fill = parent + f'a.setFillParent({enabled}); a.validate(); '
            yield owner, 'setFillParent(boolean)', fill + 'return a.getWidth();'
            yield owner, 'validate()', fill + 'p.setHeight(79); a.validate(); return a.getHeight();'
            enabled_parent = parent + f'a.setLayoutEnabled({enabled}); p.validate(); '
            yield owner, 'invalidateHierarchy()', enabled_parent + 'a.invalidateHierarchy(); return p.needsLayout() ? 1 : 0;'
            yield owner, 'setLayoutEnabled(boolean)', enabled_parent + 'a.invalidate(); a.validate(); return a.needsLayout() ? 1 : 0;'
        yield owner, 'setLayoutEnabled(boolean)', parent + 'a.setLayoutEnabled(false); a.setLayoutEnabled(true); return p.needsLayout() ? 1 : 0;'
    start = 'var g = new WidgetGroup(); var child = new Widget(); g.addActor(child); g.validate(); '
    for edit in ('g.addActor(new Actor())', 'g.addActor(child)', 'g.removeActor(new Actor())',
                 'g.removeActor(child)', 'g.removeActorAt(0,true)', 'g.clearChildren()'):
        yield WIDGET_GROUP, 'needsLayout()', start + f'{edit}; return g.needsLayout() ? 1 : 0;'
    yield WIDGET_GROUP, 'hit(float,float,boolean)', start + 'g.invalidate(); g.hit(0,0,false); return g.needsLayout() ? 1 : 0;'
    yield WIDGET_GROUP, 'hit(float,float,boolean)', start + 'child.setSize(4,9); return g.hit(1,3,true) == child ? 1 : 0;'
    nested = start + 'var b = new Group(); g.addActor(b); b.addActor(child); g.setLayoutEnabled(false); '
    yield WIDGET_GROUP, 'setLayoutEnabled(boolean)', nested + 'child.validate(); return child.needsLayout() ? 1 : 0;'
    yield WIDGET_GROUP, 'setLayoutEnabled(boolean)', nested + 'g.setLayoutEnabled(true); child.validate(); return child.needsLayout() ? 1 : 0;'
    yield WIDGET_GROUP, f'<init>({ACTOR}[])', ('var a = new Actor(); var b = new Actor(); Actor[] children = new Actor[2]; '
                                              'children[0] = a; children[1] = b; var g = new WidgetGroup(children); '
                                              'return g.getChild(0) == a && b.getParent() == g ? g.getChildren().size : -1;')
    yield WIDGET_GROUP, f'<init>({ACTOR}[])', ('var a = new Actor(); var b = new Actor(); var g = new WidgetGroup(a,b); '
                                              'return g.getChild(1) == b && a.getParent() == g ? g.getChildren().size : -1;')


def fixtures():
    yield from widget_cases()
    for signature, body in container_cases():
        yield CONTAINER, signature, body
    for name, line, count in [('HorizontalGroup', 'row', 'getRows()'), ('VerticalGroup', 'column', 'getColumns()')]:
        for signature, body in group_cases(name, line, count):
            yield UI + name, signature, body


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'widgetCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object widgetCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)')
            body = body.replace('Actor[] children = new Actor[2]', 'const children: Actor[] = []')
            yield f'function widgetCase{i}() {{ {body} }}\n'


def container_cases():
    empty = 'var c = new Container(); '
    base = 'var a = new Actor(); a.setSize(7, 13); var c = new Container(a); '
    start = base + 'c.setSize(81,61); c.pad(2,3,7,11); '
    yield '<init>()', empty + 'return c.getActor() == null && !c.isTransform() && !c.isTouchable() ? 1 : 0;'
    yield f'<init>({ACTOR})', base + 'return a.getParent() == c && c.getChild(0) == a ? 1 : 0;'
    yield 'getActor()', base + 'return c.getActor() == a ? 1 : 0;'
    for change, result in [('c.setActor(a);', 'c.getChildren().size'),
                           ('c.setActor(b);', 'a.hasParent() || b.getParent() != c ? -1 : c.getChildren().size'),
                           ('c.setActor(null);', 'a.hasParent() || c.getActor() != null ? -1 : c.getChildren().size'),
                           ('var g = new Group(); g.addActor(b); c.setActor(b);', 'g.getChildren().size')]:
        yield f'setActor({ACTOR})', base + 'var b = new Actor(); ' + change + ' return ' + result + ';'
    yield f'setActor({ACTOR})', base + 'try { c.setActor(c); return -1; } catch (Exception e) { return c.getActor() == a ? 1 : 0; }'
    for method, sig, args in [('addActor', ACTOR, 'b'), ('addActorAt', 'int,' + ACTOR, '0,b'),
                              ('addActorBefore', ACTOR + ',' + ACTOR, 'a,b'), ('addActorAfter', ACTOR + ',' + ACTOR, 'a,b')]:
        yield f'{method}({sig})', (base + f'var b = new Actor(); try {{ c.{method}({args}); return -1; }} '
                                    'catch (Exception e) { return c.getChildren().size; }')
    for sig, extra in [(ACTOR, ''), (ACTOR + ',boolean', ',false')]:
        for actor in ('a', 'new Actor()'):
            yield f'removeActor({sig})', (base + f'var removed = c.removeActor({actor}{extra}); '
                                          'return removed && c.getActor() == null && !a.hasParent() ? 1 : c.getChildren().size * 5;')
    yield 'removeActorAt(int,boolean)', base + 'return c.removeActorAt(0,true) == a && c.getActor() == null ? 1 : 0;'
    for axis in ('Width', 'Height'):
        yield 'layout()', start + f'c.fill().layout(); return a.get{axis}();'
        yield 'layout()', start + f'c.minSize(12,4).prefSize(5,14).maxSize(10,11).layout(); return a.get{axis}();'
        yield 'layout()', start + f'c.fill().maxSize(18,22).layout(); return a.get{axis}();'
    for round_flag in ('true', 'false'):
        for key in ('X', 'Y', 'Width', 'Height'):
            yield 'setRound(boolean)', start + f'c.fill(0.375f,0.4375f); c.setRound({round_flag}); c.validate(); return a.get{key}();'
    for method, call in [('clip()', 'clip()'), ('clip(boolean)', 'clip(false)'),
                         ('setClip(boolean)', 'setClip(true)'), ('getClip()', 'setClip(false)')]:
        yield method, start + f'c.validate(); c.{call}; return c.getClip() && c.isTransform() && c.needsLayout() ? 1 : 0;'
    for enabled in ('true','false'):
        for x in (-1,0,7,8,9):
            yield 'hit(float,float,boolean)', (base + f'c.setSize(8,8); c.size(18,18).clip({enabled}); '
                                                f'return c.hit({x},3,true) == a ? 1 : 0;')
    cull = ('var g = new Group(); g.setPosition(3,5); var c = new Container(g); '
            'var area = new Rectangle(2,13,19,31); c.setCullingArea(area); ')
    signature = f'setCullingArea({RECTANGLE})'
    for key in ('x', 'y', 'width', 'height'):
        yield signature, cull + f'var local = g.getCullingArea(); return local == null ? -99 : local.{key};'
    yield signature, cull + 'return c.getCullingArea() == area && g.getCullingArea() != area ? 1 : 0;'
    yield signature, cull + ('var first = g.getCullingArea(); g.setX(8); c.setCullingArea(area); '
                             'return first != null && first == g.getCullingArea() ? first.x : 0;')
    yield signature, cull + 'c.setCullingArea(null); return g.getCullingArea() == null ? 1 : 0;'
    bg = (start + 'var bg = new BaseDrawable(); bg.setLeftWidth(4); bg.setRightWidth(8); '
          'bg.setTopHeight(3); bg.setBottomHeight(6); bg.setMinWidth(17); bg.setMinHeight(23); ')
    for method, call in [(f'setBackground({DRAWABLE})', 'setBackground(bg)'),
                         (f'setBackground({DRAWABLE},boolean)', 'setBackground(bg,false)'),
                         (f'background({DRAWABLE})', 'background(bg)')]:
        for key in ('PadX','PadY','PrefWidth','PrefHeight'):
            yield method, bg + f'c.{call}; return c.get{key}();'
    yield 'getBackground()', bg + 'return c.background(bg).getBackground() == bg ? 1 : 0;'
    yield f'setBackground({DRAWABLE})', bg + 'c.setBackground(bg); c.setBackground(null); return c.getPadX();'
    yield f'setBackground({DRAWABLE},boolean)', bg + 'c.setBackground(bg,false); c.setBackground(bg,true); return c.getPadX();'
    sizes = tuple(p + a for p in ('min', 'pref', 'max') for a in ('Width', 'Height'))
    pads = ('padTop', 'padLeft', 'padBottom', 'padRight')
    for name in sizes + pads:
        read = 'get' + name[0].upper() + name[1:]
        yield read + '()', start + f'return c.{read}();'
        if name != 'minWidth':
            yield read + 'Value()', start + f'var x = new Fixed(9); c.{name}(x); return c.{read}Value() == x ? 1 : 0;'
        yield name + '(float)', start + f'return c.{name}(19).{read}();'
        yield name + f'({VALUE})', start + f'return c.{name}(Value.percentWidth(0.5f)).{read}();'
    groups = {'size': sizes, 'width': sizes[::2], 'height': sizes[1::2], 'minSize': sizes[:2],
              'prefSize': sizes[2:4], 'maxSize': sizes[4:], 'pad': pads}
    for name, keys in groups.items():
        for n in ((1,) if name in ('width', 'height') else (1, 4 if name == 'pad' else 2)):
            for kind in (VALUE, 'float'):
                args = ','.join(f'new Fixed({v})' if kind == VALUE else str(v) for v in range(19, 19 + n))
                signature = name + '(' + ','.join([kind] * n) + ')'
                for key in keys:
                    read = 'get' + key[0].upper() + key[1:]
                    yield signature, start + f'return c.{name}({args}).{read}();'
    for axis in ('X', 'Y'):
        yield 'getPad' + axis + '()', start + f'return c.getPad{axis}();'
        yield 'getFill' + axis + '()', start + f'return c.fill(0.625f,0.25f).getFill{axis}();'
        for signature, call in [('fill()', 'fill()'), ('fillX()', 'fillX()'), ('fillY()', 'fillY()'),
                                ('fill(boolean)', 'fill(true)'), ('fill(boolean,boolean)', 'fill(false,true)'),
                                ('fill(float,float)', 'fill(0.25f,0.75f)')]:
            yield signature, start + f'return c.{call}.getFill{axis}();'
    for sig, call in [('align(int)', 'align(18)'), ('top()', 'bottom().top()'), ('bottom()', 'top().bottom()'),
                      ('center()', 'left().top().center()'), ('left()', 'right().left()'), ('right()', 'left().right()')]:
        for axis in ('X','Y'):
            yield sig, start + f'c.{call}.layout(); return a.get{axis}();'
    yield 'getAlign()', start + 'return c.bottom().left().getAlign();'


def group_cases(name, line, count):
    new = f'var g = new {name}(); '
    base = (new + 'g.setSize(30,26); var a = new Actor(); a.setSize(9.5f,7.5f); '
            'var b = new Actor(); b.setSize(12,10); var c = new Actor(); c.setSize(8,13); '
            'g.addActor(a); g.addActor(b); g.addActor(c); g.space(2).wrapSpace(3).pad(1,2,3,4); ')
    yield '<init>()', new + 'return g.isTouchable() || g.isTransform() ? -1 : g.getAlign();'
    yield 'invalidate()', base + 'g.validate(); g.invalidate(); return g.needsLayout() ? 1 : 0;'
    for axis in ('Width', 'Height'):
        method = f'getPref{axis}()'
        for state in (new, new + 'g.space(2); ', base, base + 'g.wrap(); ', base + 'g.reverse().wrap(); '):
            yield method, state + f'return g.{method};'
        change = base + f'g.{method}; a.setSize(45,37); '
        yield method, change + f'return g.{method};'
        yield 'invalidate()', change + f'g.invalidate(); return g.{method};'
    for option in ['reverse', 'wrap', 'expand'] + (['wrapReverse'] if line == 'row' else []):
        get = 'get' + option[0].upper() + option[1:] + '()'
        yield get, new + f'return g.{get} ? 1 : 0;'
        yield option + '()', base + f'return g.{option}().{get} ? 1 : 0;'
        for flag in ('true', 'false'):
            yield option + '(boolean)', base + f'return g.{option}().{option}({flag}).{get} ? 1 : 0;'
    for key in ('padTop', 'padLeft', 'padBottom', 'padRight', 'space', 'wrapSpace', 'fill'):
        get = 'get' + key[0].upper() + key[1:] + '()'
        yield get, base + f'return g.{get};'
        yield key + '(float)', base + f'return g.{key}(0.625f).{get};'
        if key.startswith('pad'):
            yield 'pad(float)', base + f'return g.pad(5).{get};'
            yield 'pad(float,float,float,float)', base + f'return g.pad(4,6,8,10).{get};'
    yield 'fill()', base + 'return g.fill().getFill();'
    yield 'grow()', base + 'return g.grow().getExpand() ? g.getFill() : -1;'
    yield 'getAlign()', base + 'return g.getAlign();'
    for key, other in [('top', 'bottom'), ('bottom', 'top'), ('left', 'right'), ('right', 'left'), ('center', 'left'), ('align', 'top')]:
        arg = '18' if key == 'align' else ''
        sig = '(int)' if arg else '()'
        yield key + sig, base + f'return g.{other}().{key}({arg}).getAlign();'
        method = line + key.capitalize()
        state = base + f'g.wrap().{line}{other.capitalize()}().{method}({arg}); g.validate(); '
        for coord in ('X', 'Y'):
            yield method + sig, state + f'return a.get{coord}() + c.get{coord}() * 32;'
    for edit in ('', 'g.wrap(); ', 'g.wrap().reverse(); ', 'g.wrap(); g.setSize(12,11); '):
        yield count, base + edit + f'g.validate(); return g.{count};'
    arrangements = ['g.center()', 'g.top().right().reverse()', 'g.grow().bottom().left()',
                    'g.expand().fill(0.625f)', 'g.wrap()', 'g.wrap().reverse().right().top()',
                    f'g.wrap().center().{line}Bottom().{line}Right()', f'g.wrap().{line}Top().{line}Left()']
    if line == 'row':
        arrangements += ['g.wrap().wrapReverse()', 'g.wrap().reverse().wrapReverse().top()']
    for arrangement in arrangements:
        for coord in ('X', 'Y', 'Width', 'Height'):
            yield 'layout()', (base + f'{arrangement}; g.layout(); '
                               f'return a.get{coord}() + b.get{coord}() * 32 + c.get{coord}() * 1024;')
    for flag in ('true', 'false'):
        for coord in ('X', 'Y', 'Width', 'Height'):
            yield 'setRound(boolean)', base + f'g.setRound({flag}); g.center().validate(); return a.get{coord}();'
    sized = (new + 'var box = new Container(); box.minSize(8,9).prefSize(37,38).maxSize(15,18); '
             'g.setSize(23,25); g.addActor(box); ')
    for edit in ('g.grow()', 'g.grow().wrap()', 'g.expand().fill(0.125f)', 'g.reverse().wrap().pad(1,2,3,4)'):
        for coord in ('X', 'Y', 'Width', 'Height'):
            yield 'layout()', sized + f'{edit}; g.validate(); return box.needsLayout() ? -99 : box.get{coord}();'
