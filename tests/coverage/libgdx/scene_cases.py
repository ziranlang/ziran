"""Scene2D state transitions, hierarchy, hit testing and local coordinate spaces."""
import re

PACKAGE = 'com.badlogic.gdx.scenes.scene2d.'
ACTOR, GROUP, EVENT, INPUT = (PACKAGE + n for n in ('Actor', 'Group', 'Event', 'InputEvent'))
TYPE = INPUT + '$Type'
V = 'com.badlogic.gdx.math.Vector2'
COLOR = 'com.badlogic.gdx.graphics.Color'
TOUCH = PACKAGE + 'Touchable'
FOCUS = PACKAGE + 'utils.FocusListener$FocusEvent'
CLASSES = ('utils.FocusListener.FocusEvent', 'Event', 'InputEvent', 'InputEvent.Type', 'Actor', 'Group')
IMPORTS = [(PACKAGE + name, 'scene.c') for name in CLASSES]
IMPORTS.extend([(TOUCH, 'contracts.c'), (COLOR, 'color.c'), (V, 'gdx.c'), ('com.badlogic.gdx.math.Rectangle', 'gdx.c')])


def events():
    start = 'var e = new Event(); '
    for check in ('e.getBubbles()', '!e.isHandled()', '!e.isCancelled()', '!e.isCapture()', '!e.isStopped()'):
        yield EVENT, '<init>()', start + f'return {check} ? 1 : 0;'
    for operation in ('handle', 'cancel', 'stop'):
        for getter in ('isHandled', 'isCancelled', 'isStopped'):
            call = start + f'e.{operation}(); '
            yield EVENT, operation + '()', call + f'return e.{getter}() ? 1 : 0;'
            yield EVENT, getter + '()', call + f'e.reset(); return e.{getter}() ? 1 : 0;'
    for getter, setter, flag in [('getBubbles', 'setBubbles', 'false'), ('isCapture', 'setCapture', 'true')]:
        changed = start + f'e.{setter}({flag}); '
        yield EVENT, setter + '(boolean)', changed + f'return e.{getter}() ? 1 : 0;'
        yield EVENT, getter + '()', changed + f'e.reset(); return e.{getter}() ? 1 : 0;'
    yield EVENT, 'reset()', start + 'e.setBubbles(false); e.cancel(); e.reset(); return e.getBubbles() && !e.isHandled() && !e.isCancelled() && !e.isStopped() ? 1 : 0;'
    start = 'var e = new InputEvent(); '
    for key, kind, value in [('StageX', 'float', '-18.75f'), ('StageY', 'float', '9.25f'),
                              ('ScrollAmountX', 'float', '3.5f'), ('ScrollAmountY', 'float', '-4.5f'),
                              ('Pointer', 'int', '7'), ('KeyCode', 'int', '65'), ('Button', 'int', '2'),
                              ('Character', 'char', "'Q'"), ('TouchFocus', 'boolean', 'false')]:
        read = f'e.get{key}()'
        if kind == 'boolean':
            read += ' ? 1 : 0'
        if kind == 'char':
            read += ' + 0'
        changed = start + f'e.set{key}({value}); '
        yield INPUT, '<init>()', start + f'return {read};'
        yield INPUT, f'set{key}({kind})', changed + f'return {read};'
        yield INPUT, f'get{key}()', changed + f'return {read};'
        yield INPUT, 'reset()', changed + f'e.reset(); return {read};'
    for xy in ('StageX', 'StageY'):
        for v in ('-2147483648', '0', '-2147483392'):
            yield INPUT, 'isTouchFocusCancel()', start + f'e.set{xy}({v}); return e.isTouchFocusCancel() ? 1 : 0;'
    for i, mode in enumerate(('touchDown', 'touchUp', 'touchDragged', 'mouseMoved', 'enter', 'exit', 'scrolled', 'keyDown', 'keyUp', 'keyTyped')):
        yield TYPE, mode, f'return Type.{mode}.ordinal();'
        yield TYPE, 'values()', f'return Type.values()[{i}] == Type.{mode} ? 1 : 0;'
        yield TYPE, 'valueOf(java.lang.String)', f'return Type.valueOf("{mode}") == Type.{mode} ? 1 : 0;'
        changed = start + f'e.setType(Type.{mode}); '
        yield INPUT, f'setType({TYPE})', changed + 'var kind = e.getType(); return kind == null ? -1 : kind.ordinal();'
        yield INPUT, 'getType()', changed + f'e.reset(); return e.getType() == Type.{mode} ? 1 : 0;'
        yield INPUT, 'toString()', changed + 'return e.toString();'


def fixtures():
    yield from events()
    yield from focus_events()
    yield from actors()
    yield from groups()
    yield from coordinates()


def cases():
    for index, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'sceneCase{index}()'


def helpers(language):
    for index, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object sceneCase{index}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ')
            yield f'function sceneCase{index}() {{ {body} }}\n'


def actors():
    start = 'var a = new Actor(); '
    base = start + 'a.setBounds(-3,5,19,27); '
    for prop in ('X', 'Y', 'Width', 'Height', 'OriginX', 'OriginY', 'ScaleX', 'ScaleY', 'Rotation'):
        read = f'return a.get{prop}();'
        yield ACTOR, '<init>()', start + read
        yield ACTOR, f'get{prop}()', base + f'a.set{prop}(13.25f); ' + read
        yield ACTOR, f'set{prop}(float)', base + f'a.set{prop}(-8.75f); ' + read
    for edge in ('Right', 'Top'):
        yield ACTOR, f'get{edge}()', base + f'return a.get{edge}();'
    for align in (0, 1, 2, 4, 8, 16, 18, 12, 30):
        for axis in 'XY':
            read = f'return a.get{axis}();'
            yield ACTOR, f'get{axis}(int)', base + f'return a.get{axis}({align});'
            yield ACTOR, f'set{axis}(float,int)', base + f'a.set{axis}(33,{align}); ' + read
            yield ACTOR, 'setPosition(float,float,int)', base + f'a.setPosition(30,-10,{align}); ' + read
            yield ACTOR, 'setOrigin(int)', base + f'a.setOrigin({align}); return a.getOrigin{axis}();'
    for name, fields, arities in [('setPosition', ('X', 'Y'), [2]), ('moveBy', ('X', 'Y'), [2]),
                                  ('setSize', ('Width', 'Height'), [2]), ('sizeBy', ('Width', 'Height'), [1, 2]),
                                  ('setScale', ('ScaleX', 'ScaleY'), [1, 2]), ('scaleBy', ('ScaleX', 'ScaleY'), [1, 2]),
                                  ('setOrigin', ('OriginX', 'OriginY'), [2]), ('setBounds', ('X', 'Y', 'Width', 'Height'), [4])]:
        for n in arities:
            values = ','.join(['7.5f', '-4', '9', '13'][:n])
            for field in fields:
                yield ACTOR, name + '(' + ','.join(['float'] * n) + ')', base + f'a.{name}({values}); return a.get{field}();'
    for v in (-725, -31, 0, 19, 780):
        yield ACTOR, 'rotateBy(float)', base + f'a.setRotation(-361); a.rotateBy({v}); return a.getRotation();'
    for channel in 'rgba':
        yield ACTOR, 'getColor()', start + f'return a.getColor().{channel};'
        yield ACTOR, 'setColor(float,float,float,float)', start + f'var c = a.getColor(); a.setColor(-1,0.25f,0.5f,3); return c.{channel};'
        yield ACTOR, f'setColor({COLOR})', start + f'var c = new Color(0.5f,0.75f,0.25f,1); a.setColor(c); c.set(0,0,0,0); return a.getColor().{channel};'
    for tag in ('Target', 'ListenerActor', 'RelatedActor'):
        owner = INPUT if tag == 'RelatedActor' else EVENT
        changed = start + f'var e = new {owner.split(".")[-1]}(); e.set{tag}(a); '
        yield owner, f'set{tag}({ACTOR})', changed + f'return e.get{tag}() == a ? 1 : 0;'
        yield owner, f'get{tag}()', changed + f'e.reset(); return e.get{tag}() == null ? 1 : 0;'
    for mode in ('enabled', 'disabled', 'childrenOnly'):
        setup = base + f'a.setTouchable(Touchable.{mode}); '
        yield ACTOR, f'setTouchable({TOUCH})', setup + f'return a.getTouchable() == Touchable.{mode} ? 1 : 0;'
        yield ACTOR, 'getTouchable()', setup + 'return a.getTouchable().ordinal();'
        yield ACTOR, 'isTouchable()', setup + 'return a.isTouchable() ? 1 : 0;'
        for point in ('0,0,true', '19,0,true', '18,26,true', '0,27,true', '-1,0,false', '4,5,false'):
            yield ACTOR, 'hit(float,float,boolean)', setup + f'return a.hit({point}) == a ? 1 : 0;'
    for method, body in [('setVisible(boolean)', 'a.setVisible(false); return a.hit(2,2,false) == null ? 1 : 0;'),
                         ('isVisible()', 'return a.isVisible() ? 1 : 0;'), ('setDebug(boolean)', 'a.setDebug(true); return a.getDebug() ? 1 : 0;'),
                         ('debug()', 'return a.debug() == a && a.getDebug() ? 1 : 0;'), ('getDebug()', 'return a.getDebug() ? 1 : 0;'),
                         ('setName(java.lang.String)', 'a.setName("petal"); return a.toString();'), ('getName()', 'return a.getName() == null ? 1 : 0;'),
                         ('toString()', 'return a.toString();'), ('getUserObject()', 'return a.getUserObject() == null ? 1 : 0;'),
                         ('setUserObject(java.lang.Object)', 'var b = new Actor(); a.setUserObject(b); return a.getUserObject() == b ? 1 : 0;')]:
        yield ACTOR, method, base + body


def groups():
    base = 'var g = new Group(); var a = new Actor(); var b = new Actor(); '
    pair = base + 'g.addActor(a); g.addActor(b); '
    tree = base + 'var p = new Group(); g.addActor(p); p.addActor(a); '
    for check in ('g.isTransform()', '!g.hasChildren()', 'g.getCullingArea() == null'):
        yield GROUP, '<init>()', base + f'return {check} ? 1 : 0;'
    for sig, setup, expr in [
            (f'addActor({ACTOR})', pair, 'g.addActor(a); return g.getChildren().size;'),
            (f'addActor({ACTOR})', tree, 'g.addActor(a); return a.getParent() == g && !p.hasChildren() ? 1 : 0;'),
            (f'addActorAt(int,{ACTOR})', base, 'g.addActor(a); g.addActorAt(0,b); return g.getChild(0) == b ? 1 : 0;'),
            (f'addActorAt(int,{ACTOR})', base, 'g.addActor(a); g.addActorAt(8,b); return b.getZIndex();'),
            (f'addActorBefore({ACTOR},{ACTOR})', tree, 'g.addActorBefore(p,a); return a.getZIndex();'),
            (f'addActorAfter({ACTOR},{ACTOR})', pair, 'var c = new Actor(); g.addActorAfter(a,c); return c.getZIndex();'),
            (f'addActorAfter({ACTOR},{ACTOR})', tree, 'g.addActorAfter(b,a); return a.getZIndex();'),
            (f'removeActor({ACTOR})', pair, 'return g.removeActor(a) && !a.hasParent() ? 1 : 0;'),
            (f'removeActor({ACTOR},boolean)', pair, 'return g.removeActor(b,false) && g.getChildren().size == 1 ? 1 : 0;'),
            (f'removeActor({ACTOR},boolean)', tree, 'return g.removeActor(a,true) ? 1 : 0;'),
            ('removeActorAt(int,boolean)', pair, 'return g.removeActorAt(1,false) == b && b.getParent() == null ? 1 : 0;'),
            ('clearChildren()', tree, 'g.clearChildren(); return !p.hasParent() && a.getParent() == p ? 1 : 0;'),
            ('clearChildren(boolean)', pair, 'g.clearChildren(false); return !b.hasParent() && !a.hasParent() && !g.hasChildren() ? 1 : 0;'),
            ('findActor(java.lang.String)', tree, 'a.setName("leaf"); return g.findActor("leaf") == a ? 1 : 0;'),
            ('findActor(java.lang.String)', tree, 'a.setName("leaf"); b.setName("leaf"); g.addActor(b); return g.findActor("leaf") == b ? 1 : 0;'),
            ('findActor(java.lang.String)', tree, 'return g.findActor("absent") == null ? 1 : 0;'),
            ('swapActor(int,int)', pair, 'return g.swapActor(0,1) && a.getZIndex() == 1 ? 1 : 0;'),
            ('swapActor(int,int)', pair, 'return g.swapActor(0,2) ? 1 : 0;'),
            (f'swapActor({ACTOR},{ACTOR})', pair, 'return g.swapActor(b,a) && g.getChild(0) == b ? 1 : 0;'),
            (f'swapActor({ACTOR},{ACTOR})', tree, 'return g.swapActor(a,p) ? 1 : 0;'),
            ('getChild(int)', pair, 'return g.getChild(1) == b ? 1 : 0;'),
            ('getChildren()', pair, 'var list = g.getChildren(); g.removeActor(b); return list.size;'),
            ('hasChildren()', pair, 'return g.hasChildren() ? 1 : 0;'),
            ('setTransform(boolean)', pair, 'g.setTransform(false); return g.isTransform() ? 1 : 0;'),
            ('isTransform()', pair, 'return g.isTransform() ? 1 : 0;'),
            ('getCullingArea()', pair, 'return g.getCullingArea() == null ? 1 : 0;'),
            ('setCullingArea(com.badlogic.gdx.math.Rectangle)', base, 'var r = new Rectangle(1,2,3,4); g.setCullingArea(r); return g.getCullingArea() == r ? 1 : 0;'),
            ('setDebug(boolean,boolean)', tree, 'g.setDebug(true,true); g.setDebug(false,false); return !g.getDebug() && a.getDebug() ? 1 : 0;'),
            ('debugAll()', tree, 'return g.debugAll() == g && a.getDebug() && p.getDebug() ? 1 : 0;'),
            ('toString()', tree, 'a.setName("bud"); return g.toString().indexOf("bud");')]:
        yield GROUP, sig, setup + expr
    for sig, setup, expr in [
            ('getParent()', tree, 'return a.getParent() == p ? 1 : 0;'), ('hasParent()', base, 'return a.hasParent() ? 1 : 0;'),
            ('remove()', tree, 'return a.remove() && !p.hasChildren() && !a.remove() ? 1 : 0;'),
            ('getZIndex()', base, 'return a.getZIndex();'), ('getZIndex()', pair, 'return b.getZIndex();'),
            ('setZIndex(int)', pair, 'return a.setZIndex(42) && a.getZIndex() == 1 ? 1 : 0;'),
            ('setZIndex(int)', pair, 'return b.setZIndex(1) ? 1 : 0;'), ('setZIndex(int)', base, 'return b.setZIndex(1) ? 1 : 0;'),
            ('toFront()', pair, 'a.toFront(); return a.getZIndex();'), ('toBack()', pair, 'b.toBack(); return b.getZIndex();')]:
        yield ACTOR, sig, setup + expr
    for method in ('isDescendantOf', 'isAscendantOf'):
        for a, b in [('a', 'g'), ('g', 'a'), ('a', 'a'), ('a', 'b')]:
            yield ACTOR, f'{method}({ACTOR})', tree + f'return {a}.{method}({b}) ? 1 : 0;'
    for method in ('ascendantsVisible', 'ancestorsVisible'):
        for hidden in ('a', 'p', 'g', 'b'):
            yield ACTOR, f'{method}()', tree + f'{hidden}.setVisible(false); return a.{method}() ? 1 : 0;'
    setup = pair + 'g.setSize(50,50); a.setBounds(4,6,10,8); b.setBounds(7,9,6,5); b.setScale(2); '
    for change, query, target in [('', '10,11,true', 'b'), ('a.toFront();', '10,11,true', 'a'),
                                   ('b.setVisible(false);', '10,11,true', 'a'), ('', '17,16,true', 'b'),
                                   ('g.setTouchable(Touchable.disabled);', '10,11,true', 'null'),
                                   ('g.setTouchable(Touchable.disabled);', '10,11,false', 'b'),
                                   ('g.setTouchable(Touchable.childrenOnly);', '1,1,true', 'null'),
                                   ('g.setVisible(false);', '9,9,false', 'null'), ('', '1,1,true', 'g')]:
        yield GROUP, 'hit(float,float,boolean)', setup + change + f'return g.hit({query}) == {target} ? 1 : 0;'


def coordinates():
    base = ('var g = new Group(); var p = new Group(); var a = new Actor(); var b = new Actor(); '
            'g.addActor(p); p.addActor(a); g.addActor(b); g.setPosition(11,12); p.setPosition(4,-7); '
            'p.setScale(2,3); b.setPosition(13,2); a.setPosition(3,-1); var v = new Vector2(7,-5); ')
    for transform in ('', 'a.setScale(-3,2); a.setOrigin(1,3);', 'a.setOrigin(3,4); a.setRotation(37); a.setScale(0.5f,3); p.setRotation(-45);'):
        for owner, obj, method, arg in [(ACTOR, 'a', 'parentToLocalCoordinates', ''), (ACTOR, 'a', 'localToParentCoordinates', ''),
                                        (ACTOR, 'a', 'stageToLocalCoordinates', ''), (ACTOR, 'a', 'localToStageCoordinates', ''),
                                        (ACTOR, 'a', 'localToAscendantCoordinates', 'g'), (ACTOR, 'a', 'localToActorCoordinates', 'b'),
                                        (GROUP, 'g', 'localToDescendantCoordinates', 'a'), (INPUT, 'e', 'toCoordinates', 'a')]:
            setup = base + transform
            if owner == INPUT:
                setup += 'var e = new InputEvent(); e.setStageX(21); e.setStageY(15); '
            call = f'{obj}.{method}({arg + "," if arg else ""}v)'
            sig = f'{method}({ACTOR + "," if arg else ""}{V})'
            for field in 'xy':
                yield owner, sig, setup + f'return {call}.{field};'
            yield owner, sig, setup + f'return {call} == v ? 1 : 0;'


def focus_events():
    enum = FOCUS + '$Type'
    start = 'var e = new FocusEvent(); '
    yield FOCUS, '<init>()', start + 'return !e.isFocused() && e.getRelatedActor() == null && e.getType() == null;'
    for mode, focused in [('keyboard', 'true'), ('scroll', 'false')]:
        token = 'FocusEvent.Type.' + mode
        yield enum, mode, f'return {token}.ordinal();'
        yield enum, 'valueOf(java.lang.String)', f'return FocusEvent.Type.valueOf("{mode}") == {token};'
        yield enum, 'values()', f'var v = FocusEvent.Type.values(); v[0] = {token}; return FocusEvent.Type.values()[0].name();'
        setup = start + f'var a = new Actor(); e.setRelatedActor(a); e.setType({token}); e.setFocused({focused}); '
        yield FOCUS, 'isFocused()', setup + 'return e.isFocused();'
        yield FOCUS, 'setFocused(boolean)', setup + 'e.setFocused(!e.isFocused()); return e.isFocused();'
        yield FOCUS, 'getRelatedActor()', setup + 'return e.getRelatedActor() == a;'
        yield FOCUS, f'setRelatedActor({ACTOR})', setup + 'e.setRelatedActor(null); return e.getRelatedActor() == null;'
        yield FOCUS, 'getType()', setup + f'return e.getType() == {token};'
        yield FOCUS, f'setType({enum})', setup + 'e.setType(null); return e.getType() == null;'
        reset = setup + 'e.setTarget(a); e.cancel(); e.setBubbles(false); e.reset(); '
        for check in ('e.getRelatedActor() == null', 'e.getTarget() == null', 'e.isFocused()',
                      'e.getBubbles()', '!e.isCancelled()', f'e.getType() == {token}'):
            yield FOCUS, 'reset()', reset + 'return ' + check + ';'
