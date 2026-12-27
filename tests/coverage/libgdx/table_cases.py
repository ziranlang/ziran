"""Scene2D Table and attached Cell behavior using the pinned headless JVM."""
import re

SCENE = 'com.badlogic.gdx.scenes.scene2d.'
ACTOR = SCENE + 'Actor'
TABLE = SCENE + 'ui.Table'
CELL = SCENE + 'ui.Cell'
VALUE = SCENE + 'ui.Value'
DRAW = SCENE + 'utils.Drawable'
IMPORTS = [(TABLE, 'scene.c'), (ACTOR, 'scene.c'), (VALUE + '.Fixed', 'scene.c'),
           (SCENE + 'utils.BaseDrawable', 'records.c'), (TABLE + '.Debug', 'contracts.c')]
EMPTY = 'var t = new Table(); '
ONE = EMPTY + 'var a = new Actor(); var c = t.add(a); '


def ownership():
    yield TABLE, '<init>()', EMPTY + 'return !t.isTransform() && !t.isTouchable() && t.getCells().size == 0;'
    yield TABLE, 'getSkin()', EMPTY + 'return t.getSkin() == null;'
    yield TABLE, 'add()', EMPTY + 'return !t.add().hasActor() && t.getCells().size == 1;'
    yield TABLE, f'add({ACTOR})', ONE + 'return c.getActor() == a && a.getParent() == t;'
    yield TABLE, f'add({ACTOR}[])', ONE + 'var b = new Actor(); var d = new Actor(); return t.add(b,d).getCells().get(2).getActor() == d;'
    yield TABLE, f'stack({ACTOR}[])', EMPTY + 'var a = new Actor(); var b = new Actor(); var s = t.stack(a,b); return a.getParent() == s.getActor() && b.getParent() == s.getActor();'
    yield TABLE, 'getCells()', ONE + 'var cells = t.getCells(); t.add(); return cells.get(0) == c && cells.size == 2;'
    yield TABLE, f'getCell({ACTOR})', ONE + 'return t.getCell(a) == c && t.getCell(new Actor()) == null;'
    yield TABLE, 'getRows()', ONE + 't.row(); t.row(); t.add(); return t.getRows();'
    yield TABLE, 'getColumns()', ONE + 'c.colspan(3); t.row(); t.add(); t.row(); return t.getColumns();'
    yield TABLE, 'row()', ONE + 't.getPrefWidth(); var defaults = t.row().padLeft(8); return t.row() == defaults && t.add().getPadLeft() == 8;'
    yield TABLE, 'defaults()', EMPTY + 't.defaults().width(17).expandX(); var c = t.add(); return c.getExpandX() + c.getPrefWidth();'
    layered = EMPTY + 't.defaults().pad(2).grow(); t.columnDefaults(1).padRight(9).fill(false); t.add(); t.add(); t.row().padTop(7).expand(false,false); t.add(); var c = t.add(); '
    for value in ('c.getPadX()', 'c.getPadY()', 'c.getFillX()', 'c.getExpandY()', 't.columnDefaults(1).getPadRight()'):
        yield TABLE, 'columnDefaults(int)', layered + f'return {value};'
    for suffix, args in (('', ''), (',boolean', ',false')):
        yield TABLE, f'removeActor({ACTOR}{suffix})', ONE + f'return t.removeActor(a{args}) && !c.hasActor() && !a.hasParent() && !t.removeActor(a{args});'
    yield TABLE, 'removeActorAt(int,boolean)', ONE + 'return t.removeActorAt(0,true) == a && !c.hasActor();'
    yield TABLE, 'clearChildren(boolean)', ONE + 't.row(); t.clearChildren(false); return !a.hasParent() && t.getRows() == 0 && t.getCells().size == 0;'
    yield TABLE, 'reset()', layered + 't.pad(6).left().debugCell(); t.reset(); t.add(); var next = t.add(); return !t.getDebug() && t.getPadY() == 0 && t.getAlign() == 1 && next.getPadX() == 0;'
    for signature, body in [
            ('getActor()', 'return c.getActor() == a;'), ('getTable()', 'return c.getTable() == t;'),
            (f'setTable({TABLE})', 'var other = new Table(); c.setTable(other); return c.getTable() == other && a.getParent() == t;'),
            ('getRow()', 'c.row(); return t.add().getRow();'), ('getColumn()', 'c.colspan(3); return t.add().getColumn();'),
            ('row()', 'c.row(); return c.isEndRow() && t.getRows() == 1;'), ('hasActor()', 'return c.hasActor() && !t.add().hasActor();'),
            ('isEndRow()', 't.getPrefHeight(); var b = t.add(new Actor()); return !c.isEndRow() && b.getColumn() == 1;'),
            (f'setActor({ACTOR})', 'var b = new Actor(); c.setActor(b); return !a.hasParent() && b.getParent() == t && c.getActor() == b;'),
            ('clearActor()', 'return !c.clearActor().hasActor() && !a.hasParent();'),
            ('toString()', 'a.setName("petal"); return c.toString();')]:
        yield CELL, signature, ONE + body


def settings():
    bg = (EMPTY + 'var d = new BaseDrawable(); d.setTopHeight(2); d.setLeftWidth(3); '
          'd.setBottomHeight(5); d.setRightWidth(7); d.setMinWidth(60); ')
    yield TABLE, 'getBackground()', bg + 't.setBackground(d); return t.getBackground() == d;'
    yield TABLE, f'background({DRAW})', bg + 'return t.background(d).getPrefWidth();'
    yield TABLE, f'setBackground({DRAW})', bg + 't.validate(); t.setBackground(d); return t.needsLayout() && t.getPadY() == 7;'
    for edge in ('Top', 'Left', 'Bottom', 'Right'):
        yield TABLE, 'background' + edge, bg + f't.background(d); return Table.background{edge}.get(t);'
        yield TABLE, 'getPad' + edge + '()', bg + f'return t.background(d).getPad{edge}();'
        yield TABLE, 'getPad' + edge + 'Value()', EMPTY + f'return t.getPad{edge}Value() == Table.background{edge};'
        yield TABLE, f'pad{edge}(float)', bg + f'return t.pad{edge}(12).background(d).getPad{edge}();'
        yield TABLE, f'pad{edge}({VALUE})', EMPTY + f'var v = new Fixed(7); return t.pad{edge}(v).getPad{edge}Value() == v;'
    for kind in ('float', VALUE):
        for count in (1, 4):
            values = [str(v) if kind == 'float' else f'new Fixed({v})' for v in range(3, 3 + count)]
            suffix = 'pad(' + ','.join([kind] * count) + ')'
            for axis in 'XY':
                yield TABLE, suffix, EMPTY + f't.getMinWidth(); t.pad({",".join(values)}); return t.getMin{"Width" if axis == "X" else "Height"}();'
    for axis in 'XY':
        yield TABLE, f'getPad{axis}()', bg + f'return t.background(d).getPad{axis}();'
    for method in ('top', 'left', 'bottom', 'right', 'center'):
        yield TABLE, method + '()', EMPTY + f'return t.align(30).{method}().getAlign();'
    yield TABLE, 'align(int)', EMPTY + 'return t.align(10).getAlign();'
    yield TABLE, 'getAlign()', EMPTY + 'return t.bottom().right().getAlign();'
    for method, call in [('clip()', 'clip()'), ('clip(boolean)', 'clip(false)'), ('setClip(boolean)', 'setClip(true)')]:
        yield TABLE, method, EMPTY + f't.clip(false); t.validate(); t.{call}; return t.getClip() == t.isTransform() && t.needsLayout();'
    yield TABLE, 'getClip()', EMPTY + 'return t.clip().getClip();'
    for x in (-1, 0, 9, 10):
        yield TABLE, 'hit(float,float,boolean)', ONE + f't.setSize(10,10); c.size(20); t.clip(); return t.hit({x},5,true) == a;'
    for method in ('debugTable', 'debugActor', 'debugCell', 'debug', 'debugAll'):
        yield TABLE, method + '()', ONE + f'return t.{method}().getTableDebug().ordinal();'
    yield TABLE, 'debugAll()', ONE + 't.debugAll(); return a.getDebug();'
    yield TABLE, 'setDebug(boolean)', ONE + 't.debugActor(); t.setDebug(false); return !t.getDebug() && t.getTableDebug() == Debug.none;'
    yield TABLE, 'getTableDebug()', EMPTY + 'return t.getTableDebug().name();'
    for mode in ('none', 'actor', 'cell', 'table', 'all'):
        yield TABLE, f'debug({TABLE}$Debug)', EMPTY + f'return t.debug(Debug.{mode}).getTableDebug().name();'
    for target in ('Table', 'Actor', 'Cell'):
        yield TABLE, f'debug{target}Color', f'return Table.debug{target}Color.toString();'


def sizes():
    grid = (ONE + 't.pad(2,3,5,7); c.minSize(4,5).prefSize(21,12).pad(2).space(4).expand(1,2).fill().maxWidth(34); '
            'var b = t.add(new Actor()).minSize(3,7).prefSize(12,18).space(6).expand(3,0).right().top(); '
            't.row(); var d = t.add(new Actor()).minSize(20,4).prefSize(61,11).colspan(2).spaceTop(8).pad(1).fill(0.75f,0.5f).bottom(); ')
    for method in ('getMinWidth', 'getMinHeight', 'getPrefWidth', 'getPrefHeight'):
        yield TABLE, method + '()', grid + f'return t.{method}();'
    for p in ('Top', 'Left', 'Bottom', 'Right'):
        for c in ('c', 'b', 'd'):
            yield CELL, 'getComputedPad' + p + '()', grid + f't.getPrefWidth(); return {c}.getComputedPad{p}();'
    for w, h in ((15, 9), (52, 31), (135, 97)):
        placed = grid + f't.setSize({w},{h}); t.layout(); '
        for dim in ('Row', 'Column'):
            for kind in ('', 'Pref', 'Min'):
                method = 'get' + dim + kind + ('Height' if dim == 'Row' else 'Width')
                for i in range(2):
                    yield TABLE, method + '(int)', placed + f'return t.{method}({i});'
        for c in ('c', 'b', 'd'):
            for key in ('X', 'Y', 'Width', 'Height'):
                yield TABLE, 'layout()', placed + f'return {c}.getActor{key}();'
        for y in (-10, 4, 17, 81):
            yield TABLE, 'getRow(float)', placed + f'return t.getRow({y});'
    for flag in ('true', 'false'):
        for prop in ('X', 'Y', 'Width', 'Height'):
            yield TABLE, 'setRound(boolean)', ONE + f't.setSize(55,46); t.setRound({flag}); c.size(13.25f,12.5f); t.validate(); return a.get{prop}();'
    for align in ('left().top()', 'right().bottom()', 'center()'):
        for prop in ('X', 'Y', 'Width', 'Height'):
            yield TABLE, 'layout()', ONE + f't.setSize(90,80); t.{align}; c.size(5,8).uniform(); t.add().size(20,20).uniform(); t.row(); t.add().size(10,4).uniform(); t.layout(); return a.get{prop}();'
    yield TABLE, 'invalidate()', ONE + 'c.size(5); t.validate(); c.size(23); t.invalidate(); return t.getPrefWidth();'
    yield TABLE, 'layout()', ONE + 't.setSize(80,90); c.colspan(3).prefSize(45,20).pad(2); t.layout(); return t.getColumnWidth(1);'


def fixtures():
    yield from ownership()
    yield from settings()
    yield from sizes()


def cases():
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'tableCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object tableCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ')
            yield f'function tableCase{i}() {{ {body} }}\n'
