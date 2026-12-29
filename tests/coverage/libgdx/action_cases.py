"""Scene2D action lifetimes, interpolated values and actor updates."""
import re

SCENE = 'com.badlogic.gdx.scenes.scene2d.'
PACKAGE = SCENE + 'actions.'
ACTOR, GROUP, ACTION, TOUCH = (SCENE + n for n in ('Actor', 'Group', 'Action', 'Touchable'))
CURVE = 'com.badlogic.gdx.math.Interpolation'
COLOR = 'com.badlogic.gdx.graphics.Color'
TEMPORAL = PACKAGE + 'TemporalAction'
CLASSES = tuple(n + 'Action' for n in ('Float', 'Int', 'MoveTo', 'ScaleTo', 'SizeTo', 'RotateTo',
                                         'MoveBy', 'ScaleBy', 'SizeBy', 'RotateBy', 'Alpha', 'Color',
                                         'Visible', 'Touchable', 'RemoveActor', 'Parallel', 'Sequence', 'Delay',
                                         'TimeScale', 'After', 'Add', 'Remove', 'Repeat', 'AddListener', 'RemoveListener', 'Layout', 'Runnable', 'CountdownEvent'))
IMPORTS = [(PACKAGE + name, 'scene.c') for name in CLASSES]
IMPORTS.append((PACKAGE + "Actions", "scene.c"))
IMPORTS.extend([(ACTOR, 'scene.c'), (GROUP, 'scene.c'), (TOUCH, 'contracts.c'),
                (COLOR, 'color.c'), (CURVE, 'math.c')])


def numeric_actions():
    for name, kind in [('IntAction', 'int'), ('FloatAction', 'float')]:
        owner = PACKAGE + name
        for n in (0, 2, 3, 4):
            args = ','.join(['-13', '16', '4', 'Interpolation.pow2In'][:n])
            signature = ','.join([kind, kind, 'float', CURVE][:n])
            for dt in (0, 1, 2, 4, 7):
                yield owner, f'<init>({signature})', f'var t = new {name}({args}); t.act({dt}); return t.getValue();'
        start = f'var t = new {name}(-7,11,4); '
        for prop in ('Start', 'End', 'Value'):
            yield owner, f'get{prop}()', start + f'return t.get{prop}();'
            yield owner, f'set{prop}({kind})', start + f't.set{prop}(-41); return t.get{prop}();'
    start = 'var t = new FloatAction(-7,13,4); '
    for method, body in [('act(float)', 'return t.act(1) ? 1 : 0;'),
                         ('act(float)', 't.act(2); return t.act(2) ? 1 : 0;'),
                         ('act(float)', 't.act(5); t.act(1); return t.getTime();'),
                         ('finish()', 't.finish(); return t.isComplete() ? 1 : 0;'),
                         ('finish()', 't.finish(); t.act(0); return t.getValue();'),
                         ('restart()', 't.act(4); t.restart(); t.act(1); return t.getValue();'),
                         ('reset()', 't.setReverse(true); t.setInterpolation(Interpolation.fade); t.act(4); t.reset(); return t.isReverse() || t.isComplete() || t.getInterpolation() != null ? 1 : 0;'),
                         ('getTime()', 't.act(2.5f); return t.getTime();'), ('setTime(float)', 't.setTime(2); t.act(1); return t.getValue();'),
                         ('getDuration()', 't.reset(); return t.getDuration();'), ('setDuration(float)', 't.setDuration(8); t.act(2); return t.getValue();'),
                         ('getInterpolation()', 'return t.getInterpolation() == null ? 1 : 0;'),
                         (f'setInterpolation({CURVE})', 't.setInterpolation(Interpolation.pow2In); t.act(2); return t.getValue();'),
                         ('isReverse()', 'return t.isReverse() ? 1 : 0;'), ('setReverse(boolean)', 't.setReverse(true); t.act(1); return t.getValue();'),
                         ('isComplete()', 't.act(2); return t.isComplete() ? 1 : 0;')]:
        yield TEMPORAL, method, start + body
    for args in ('2147483647,-100', '-2147483648,2147483647', '7,-12'):
        for dt in (0, 1, 3):
            yield TEMPORAL, 'act(float)', f'var t = new IntAction({args},3); t.act({dt}); return t.getValue();'


def transforms():
    for name, method, fields, read in [
            ('MoveTo', 'Position', ('X', 'Y'), ('X', 'Y')), ('ScaleTo', 'Scale', ('X', 'Y'), ('ScaleX', 'ScaleY')),
            ('SizeTo', 'Size', ('Width', 'Height'), ('Width', 'Height')),
            ('MoveBy', 'Amount', ('AmountX', 'AmountY'), ('X', 'Y')),
            ('ScaleBy', 'Amount', ('AmountX', 'AmountY'), ('ScaleX', 'ScaleY')),
            ('SizeBy', 'Amount', ('AmountWidth', 'AmountHeight'), ('Width', 'Height')),
            ('RotateBy', 'Amount', ('Amount',), ('Rotation',)), ('RotateTo', 'Rotation', ('Rotation',), ('Rotation',))]:
        owner = PACKAGE + name + 'Action'
        start = f'var a = new Actor(); a.setBounds(1,2,6,8); a.setRotation(350); var t = new {name}Action(); '
        for prop in fields:
            yield owner, '<init>()', start + f'return t.get{prop}();'
            yield owner, f'set{prop}(float)', start + f't.set{prop}(7); return t.get{prop}();'
            yield owner, f'get{prop}()', start + f't.set{prop}(13); return t.get{prop}();'
        for n in ([1, 2] if name.startswith('Scale') else [len(fields)]):
            values = ','.join(['18', '-4'][:n])
            setup = start + f't.set{method}({values}); t.setDuration(4); a.addAction(t); '
            for prop in read:
                for steps in ('a.act(0);', 'a.act(1); a.act(2);', 'a.act(4);'):
                    yield owner, f'set{method}(' + ','.join(['float'] * n) + ')', setup + steps + f' return a.get{prop}();'
    start = 'var a = new Actor(); a.setBounds(2,3,6,8); var t = new MoveToAction(); t.setDuration(2); a.addAction(t); '
    for sig, body in [('setPosition(float,float,int)', 't.setPosition(20,30,1); a.act(1); return a.getX();'),
                      ('setStartPosition(float,float)', 't.setStartPosition(7,9); return t.getStartY();'),
                      ('getStartX()', 't.setPosition(20,30,1); a.act(1); return t.getStartX();'),
                      ('getStartY()', 't.setPosition(20,30,2); a.act(1); return t.getStartY();'),
                      ('getAlignment()', 'return t.getAlignment();'), ('setAlignment(int)', 't.setAlignment(1); a.act(1); return a.getY();'),
                      ('reset()', 't.setAlignment(2); t.reset(); return t.getAlignment();')]:
        yield PACKAGE + 'MoveToAction', sig, start + body
    start = 'var a = new Actor(); a.setRotation(350); var t = new RotateToAction(true); '
    for sig, body in [('<init>(boolean)', 't.setDuration(2); t.setRotation(10); a.addAction(t); a.act(1); return a.getRotation();'),
                      ('setUseShortestDirection(boolean)', 't.setUseShortestDirection(false); return t.isUseShortestDirection() ? 1 : 0;'),
                      ('isUseShortestDirection()', 'return t.isUseShortestDirection() ? 1 : 0;')]:
        yield PACKAGE + 'RotateToAction', sig, start + body


def lifecycle():
    start = 'var a = new Actor(); var b = new Actor(); var t = new MoveByAction(); t.setAmount(8,12); t.setDuration(4); '
    for sig, body in [(f'setActor({ACTOR})', 't.setActor(a); t.setActor(b); return t.getTarget() == a && t.getActor() == b ? 1 : 0;'),
                      (f'setTarget({ACTOR})', 't.setTarget(b); a.addAction(t); a.act(1); return b.getX();'),
                      ('getActor()', 'a.addAction(t); a.act(4); return t.getActor() == null ? 1 : 0;'),
                      ('getTarget()', 'a.addAction(t); a.removeAction(t); return t.getTarget() == a ? 1 : 0;'),
                      ('reset()', 't.setActor(a); t.reset(); return t.getTarget() == null && t.getActor() == null ? 1 : 0;'),
                      ('toString()', 'return t.toString();')]:
        yield ACTION, sig, start + body
    for sig, body in [(f'addAction({ACTION})', 'a.addAction(t); return t.getActor() == a ? 1 : 0;'),
                      (f'removeAction({ACTION})', 'a.addAction(t); a.removeAction(t); return t.getActor() == null && !a.hasActions() ? 1 : 0;'),
                      ('getActions()', 'a.addAction(t); return a.getActions().get(0) == t ? 1 : 0;'),
                      ('clearActions()', 'a.addAction(t); a.addAction(new FloatAction()); a.clearActions(); return a.getActions().size;'),
                      ('hasActions()', 'a.addAction(t); a.act(1); return a.hasActions() ? 1 : 0;'),
                      ('act(float)', 'a.addAction(t); a.act(2); a.moveBy(-5,1); a.act(2); return a.getX();')]:
        yield ACTOR, sig, start + body
    tree = start + 'var g = new Group(); g.addActor(b); g.addActor(a); b.addAction(new RemoveActorAction()); a.addAction(t); g.act(1); '
    yield GROUP, 'act(float)', tree + 'return a.getY();'
    yield GROUP, 'act(float)', tree + 'return g.getChildren().size;'
    for name, prop, kind, value, check in [('VisibleAction', 'Visible', 'boolean', 'false', 'a.isVisible()'),
                                           ('TouchableAction', 'Touchable', TOUCH, 'Touchable.disabled', 'a.isTouchable()')]:
        owner = PACKAGE + name
        base = f'var a = new Actor(); var t = new {name}(); '
        getter = 'isVisible' if prop == 'Visible' else 'getTouchable'
        yield owner, '<init>()', base + ('return t.isVisible() ? 1 : 0;' if prop == 'Visible' else 'return t.getTouchable() == null ? 1 : 0;')
        changed = base + f't.set{prop}({value}); '
        yield owner, f'set{prop}({kind})', changed + f'a.addAction(t); a.act(0); return {check} ? 1 : 0;'
        yield owner, getter + '()', changed + f'return t.{getter}() == {value} ? 1 : 0;'
        yield owner, 'act(float)', changed + 't.setTarget(a); return t.act(1) ? 1 : 0;'
    base = 'var a = new Actor(); var g = new Group(); g.addActor(a); var t = new RemoveActorAction(); t.setTarget(a); '
    for sig, body in [('<init>()', 't.act(0);'), ('act(float)', 't.act(0); g.addActor(a); t.act(0);'),
                      ('restart()', 't.act(0); g.addActor(a); t.restart(); t.act(0);')]:
        yield PACKAGE + 'RemoveActorAction', sig, base + body + ' return a.hasParent() ? 1 : 0;'


def colors():
    for name in ('AlphaAction', 'ColorAction'):
        owner = PACKAGE + name
        base = f'var a = new Actor(); var t = new {name}(); var c = new Color(0.25f,0.5f,0.75f,0.5f); '
        yield owner, '<init>()', base + 'return t.getColor() == null ? 1 : 0;'
        yield owner, 'getColor()', base + 'a.addAction(t); a.act(0); return t.getColor() == a.getColor() ? 1 : 0;'
        yield owner, f'setColor({COLOR})', base + 't.setColor(c); t.setDuration(4); t.act(1); return c.a;'
        yield owner, 'reset()', base + 't.setColor(c); t.reset(); return t.getColor() == null ? 1 : 0;'
        setup = base + 't.setDuration(4); a.addAction(t); '
        if name == 'AlphaAction':
            yield owner, 'setAlpha(float)', setup + 't.setAlpha(0.25f); a.act(2); return a.getColor().a;'
            yield owner, 'getAlpha()', setup + 't.setAlpha(0.125f); return t.getAlpha();'
        else:
            for field in 'rgba':
                yield owner, f'setEndColor({COLOR})', setup + f't.setEndColor(c); a.act(2); return a.getColor().{field};'
                yield owner, 'getEndColor()', setup + f't.setEndColor(c); c.set(0,0,0,0); return t.getEndColor().{field};'


def fixtures():
    yield from numeric_actions()
    yield from transforms()
    yield from lifecycle()
    yield from colors()
    yield from compositions()
    yield from factories()
    yield from repetitions()
    yield from listener_actions()
    yield from countdown_actions()
    yield from runnable_actions()


def cases():
    for index, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'actionCase{index}()'


def helpers(language):
    for index, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object actionCase{index}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ')
            body = body.replace('catch (Exception e)', 'catch (e)').replace('.class', '')
            yield f'function actionCase{index}() {{ {body} }}\n'


def compositions():
    base = 'var a = new Actor(); var m = new MoveByAction(); m.setAmount(8,4); m.setDuration(2); '
    for name in ('ParallelAction', 'SequenceAction'):
        owner = PACKAGE + name
        for n in range(6):
            args = ','.join('new DelayAction(1)' for _ in range(n))
            sig = ','.join([ACTION] * n)
            yield owner, f'<init>({sig})', base + f'var p = new {name}({args}); return p.getActions().size;'
        setup = base + f'var p = new {name}(new DelayAction(1),m); a.addAction(p); '
        for ticks in range(1, 5):
            yield owner, 'act(float)', setup + 'a.act(1); ' * ticks + 'return a.getX();'
        yield owner, 'restart()', setup + 'a.act(1); p.restart(); a.act(1); return a.getX();'
    setup = base + 'var p = new ParallelAction(m); '
    for method, expr in [('reset()', 'p.reset(); return p.getActions().size;'),
                         ('getActions()', 'return p.getActions().get(0) == m ? 1 : 0;'),
                         (f'addAction({ACTION})', 'a.addAction(p); var t = new FloatAction(); p.addAction(t); return t.getActor() == a ? 1 : 0;'),
                         (f'setActor({ACTOR})', 'p.setActor(a); return m.getActor() == a ? 1 : 0;'),
                         ('toString()', 'p.addAction(new DelayAction()); return p.toString();')]:
        yield PACKAGE + 'ParallelAction', method, setup + expr
    start = base + 'var t = new DelayAction(2); t.setAction(m); a.addAction(t); '
    for method, expr in [('<init>()', 'return new DelayAction().getTime();'), ('<init>(float)', 'return t.getDuration();'),
                         ('getTime()', 'a.act(1); return t.getTime();'), ('getDuration()', 'return t.getDuration();'),
                         ('setTime(float)', 't.setTime(1.5f); a.act(1); return a.getX();'),
                         ('setDuration(float)', 't.setDuration(0.25f); a.act(1); return a.getX();'),
                         ('finish()', 't.finish(); a.act(1); return a.getX();'),
                         ('restart()', 'a.act(1); t.restart(); return t.getTime();')]:
        yield PACKAGE + 'DelayAction', method, start + expr
    for method, expr in [(f'setActor({ACTOR})', 't.setActor(null); return m.getActor() == null ? 1 : 0;'),
                         (f'setTarget({ACTOR})', 'var b = new Actor(); t.setTarget(b); a.act(3); return b.getX();'),
                         (f'setAction({ACTION})', 't.setAction(null); return t.getAction() == null ? 1 : 0;'),
                         ('getAction()', 'return t.getAction() == m ? 1 : 0;'),
                         ('act(float)', 't.act(1); t.act(1.5f); return a.getY();'), ('toString()', 'return t.toString();'),
                         ('reset()', 't.reset(); return t.getAction() == null ? 1 : 0;'),
                         ('restart()', 'm.act(1); t.restart(); return m.getTime();')]:
        yield PACKAGE + 'DelegateAction', method, start + expr
    start = base + 'var t = new TimeScaleAction(); t.setAction(m); a.addAction(t); '
    for method, expr in [('<init>()', 'return t.getScale();'), ('setScale(float)', 't.setScale(0.5f); a.act(1); return a.getX();'),
                         ('getScale()', 't.setScale(1.25f); return t.getScale();')]:
        yield PACKAGE + 'TimeScaleAction', method, start + expr
    for name in ('AddAction', 'RemoveAction'):
        owner = PACKAGE + name
        start = base + f'var t = new {name}(); '
        yield owner, '<init>()', start + 'return t.getAction() == null ? 1 : 0;'
        start += 't.setAction(m); t.setTarget(a); '
        yield owner, f'setAction({ACTION})', start + 't.setAction(null); return t.getAction() == null ? 1 : 0;'
        yield owner, 'getAction()', start + 'return t.getAction() == m ? 1 : 0;'
        yield owner, 'reset()', start + 't.reset(); return t.getAction() == null ? 1 : 0;'
        if name == 'AddAction':
            yield owner, 'act(float)', start + 't.act(0); a.act(1); return a.getX();'
            yield owner, 'restart()', start + 't.act(0); a.act(1); t.restart(); return m.getTime();'
        else:
            yield owner, 'act(float)', start + 'a.addAction(m); t.act(0); return a.hasActions() ? 1 : 0;'
    start = base + 'var t = new AfterAction(); t.setAction(m); a.addAction(new DelayAction(2)); a.addAction(t); '
    yield PACKAGE + 'AfterAction', '<init>()', start + 'a.act(1); return a.getX();'
    yield PACKAGE + 'AfterAction', f'setTarget({ACTOR})', start + 't.setTarget(a); a.act(1); a.act(1); return a.getX();'
    yield PACKAGE + 'AfterAction', 'restart()', start + 't.restart(); a.act(1); return a.getX();'


def factories():
    owner = PACKAGE + 'Actions'
    start = 'var a = new Actor(); a.setBounds(3,5,6,8); '
    for name, args, types, expr in [
            ('moveTo', '13,17', 'float,float', 'a.getX()'), ('moveBy', '9,13', 'float,float', 'a.getY()'),
            ('moveToAligned', '15,23,1', 'float,float,int', 'a.getX()'), ('sizeTo', '20,40', 'float,float', 'a.getWidth()'),
            ('sizeBy', '7,9', 'float,float', 'a.getHeight()'), ('scaleTo', '5,9', 'float,float', 'a.getScaleX()'),
            ('scaleBy', '4,3', 'float,float', 'a.getScaleY()'), ('rotateTo', '150', 'float', 'a.getRotation()'),
            ('rotateBy', '390', 'float', 'a.getRotation()'), ('color', 'new Color(0,1,0,1)', COLOR, 'a.getColor().r'),
            ('alpha', '0.25f', 'float', 'a.getColor().a'), ('fadeIn', '', '', 'a.getColor().a'), ('fadeOut', '', '', 'a.getColor().a')]:
        for extra, sig in [('', ''), ('4', 'float'), ('4,Interpolation.pow2In', f'float,{CURVE}')]:
            if not extra and not args:
                continue
            params = ','.join(filter(None, [args, extra]))
            signature = ','.join(filter(None, [types, sig]))
            setup = start + ('a.getColor().a = 0;' if name == 'fadeIn' else '')
            yield owner, f'{name}({signature})', setup + f'a.addAction(Actions.{name}({params})); a.act(1); return {expr};'
    for name in ('parallel', 'sequence'):
        for i in range(6):
            args = ','.join(['Actions.moveBy(1,2)'] * i)
            sig = ','.join([ACTION] * i)
            yield owner, f'{name}({sig})', start + f'a.addAction(Actions.{name}({args})); a.act(1); return a.getX();'
    setup = start + 'var m = new MoveByAction(); m.setAmount(8,4); m.setDuration(2); var b = new Actor(); '
    for sig, body in [('show()', 'a.setVisible(false); a.addAction(Actions.show()); a.act(0); return a.isVisible() ? 1 : 0;'),
                      ('hide()', 'a.addAction(Actions.hide()); a.act(0); return a.isVisible() ? 1 : 0;'),
                      ('visible(boolean)', 'a.addAction(Actions.visible(false)); a.act(0); return a.isVisible() ? 1 : 0;'),
                      (f'touchable({TOUCH})', 'a.addAction(Actions.touchable(Touchable.disabled)); a.act(0); return a.isTouchable() ? 1 : 0;'),
                      ('removeActor()', 'var g = new Group(); g.addActor(a); a.addAction(Actions.removeActor()); a.act(0); return g.getChildren().size;'),
                      (f'removeActor({ACTOR})', 'var g = new Group(); g.addActor(b); a.addAction(Actions.removeActor(b)); a.act(0); return b.hasParent() ? 1 : 0;'),
                      ('delay(float)', 'a.addAction(Actions.delay(2)); a.act(1); return a.hasActions() ? 1 : 0;'),
                      (f'delay(float,{ACTION})', 'a.addAction(Actions.delay(0.5f,m)); a.act(1); return a.getX();'),
                      (f'timeScale(float,{ACTION})', 'a.addAction(Actions.timeScale(0.25f,m)); a.act(1); return a.getX();'),
                      (f'after({ACTION})', 'a.addAction(Actions.delay(2)); a.addAction(Actions.after(m)); a.act(1); return a.getX();'),
                      (f'addAction({ACTION})', 'a.addAction(Actions.addAction(m)); a.act(1); return a.getX();'),
                      (f'addAction({ACTION},{ACTOR})', 'a.addAction(Actions.addAction(m,b)); a.act(1); return b.hasActions() ? 1 : 0;'),
                      (f'removeAction({ACTION})', 'a.addAction(m); a.addAction(Actions.removeAction(m)); a.act(1); return a.hasActions() ? 1 : 0;'),
                      (f'removeAction({ACTION},{ACTOR})', 'b.addAction(m); a.addAction(Actions.removeAction(m,b)); a.act(1); return b.hasActions() ? 1 : 0;'),
                      (f'targeting({ACTOR},{ACTION})', 'a.addAction(Actions.targeting(b,m)); a.act(1); return b.getX();'),
                      ('moveTo(float,float)', 'var t = Actions.moveTo(2,3); a.addAction(t); a.act(1); var v = Actions.moveTo(7,8); return t == v && v.getTarget() == null ? 1 : 0;'),
                      ('show()', 'var t = Actions.hide(); a.addAction(t); a.clearActions(); return t == Actions.show() ? 1 : 0;')]:
        yield owner, sig, setup + body


def repetitions():
    owner = PACKAGE + 'RepeatAction'
    start = 'var r = new RepeatAction(); '
    yield owner, '<init>()', start + 'return r.act(1);'
    yield owner, 'getCount()', start + 'return r.getCount();'
    child = 'var a = new Actor(); var m = new MoveByAction(); m.setAmount(6,0); m.setDuration(2); '
    for count in ('0', '1', '3', 'RepeatAction.FOREVER', '-2'):
        setup = child + start + f'r.setCount({count}); r.setAction(m); r.setActor(a); '
        yield owner, 'setCount(int)', setup + 'return r.getCount();'
        for ticks in (1, 2, 3, 6, 7):
            prior = 'r.act(1); ' * (ticks - 1)
            yield owner, 'setCount(int)', setup + prior + 'return r.act(1) ? a.getX() + 100 : a.getX();'
            factory = child + f'var r = Actions.repeat({count},m); a.addAction(r); '
            yield PACKAGE + 'Actions', f'repeat(int,{ACTION})', factory + 'a.act(1); ' * ticks + 'return a.hasActions() ? a.getX() : a.getX()+100;'
        yield owner, 'finish()', setup + 'r.finish(); return r.act(1);'
        yield owner, 'finish()', setup + 'r.act(1); r.finish(); return r.act(1);'
        yield owner, 'restart()', setup + 'r.act(1); r.act(1); r.finish(); r.restart(); return r.act(2) ? a.getX()+100 : a.getX();'
    for ticks in (1, 2, 5):
        setup = child + 'var r = Actions.forever(m); a.addAction(r); '
        yield PACKAGE + 'Actions', f'forever({ACTION})', setup + 'a.act(1); ' * ticks + 'return a.hasActions() ? a.getX() : -1;'


def listener_actions():
    actions = PACKAGE + 'Actions'
    listener = SCENE + 'EventListener'
    for verb in ('add', 'remove'):
        name = verb.title() + 'ListenerAction'
        owner = PACKAGE + name
        start = f'var r = new {name}(); var l = new InputListener(); '
        yield owner, '<init>()', start + 'return r.getListener() == null && !r.getCapture();'
        yield owner, 'getListener()', start + 'r.setListener(l); return r.getListener() == l;'
        yield owner, f'setListener({listener})', start + 'r.setListener(l); r.setListener(null); return r.getListener() == null;'
        for capture in ('true', 'false'):
            setup = start + f'r.setListener(l); r.setCapture({capture}); '
            yield owner, 'getCapture()', setup + 'return r.getCapture();'
            yield owner, 'reset()', setup + 'r.reset(); return r.getListener() == null && r.getCapture();'
            actors = 'var a = new Actor(); var b = new Actor(); '
            if verb == 'remove':
                actors += 'b.addListener(l); b.addCaptureListener(l); '
            result = 'return b.getListeners().size + 10*b.getCaptureListeners().size;'
            direct = setup + actors + 'r.setTarget(b); '
            yield owner, 'act(float)', direct + 'return r.act(1);'
            yield owner, 'setCapture(boolean)', direct + 'r.act(1); ' + result
            for extra, sig, host in [('', '', 'b'), (',b', ',' + ACTOR, 'a')]:
                factory = f'Actions.{verb}Listener(l,{capture}{extra})'
                method = f'{verb}Listener({listener},boolean{sig})'
                yield actions, method, 'var l = new InputListener(); ' + actors + f'{host}.addAction({factory}); {host}.act(1); ' + result
    owner = PACKAGE + 'LayoutAction'
    start = 'var r = new LayoutAction(); var w = new Widget(); '
    yield owner, '<init>()', start + 'return r.isEnabled();'
    for enabled in ('true', 'false'):
        setup = start + f'r.setLayoutEnabled({enabled}); r.setTarget(w); '
        yield owner, 'isEnabled()', setup + 'return r.isEnabled();'
        yield owner, 'act(float)', setup + 'return r.act(0);'
        yield owner, 'setLayoutEnabled(boolean)', setup + 'r.act(1); w.invalidate(); w.validate(); return w.needsLayout();'
        yield actions, 'layout(boolean)', start + f'w.addAction(Actions.layout({enabled})); w.act(1); w.invalidate(); w.validate(); return w.needsLayout();'
    method = f'setTarget({ACTOR})'
    yield owner, method, start + 'r.setTarget(w); r.setTarget(null); return r.getTarget() == null;'
    yield owner, method, start + 'r.setTarget(w); try { r.setTarget(new Actor()); } catch (Exception e) { return r.getTarget() == w; } return false;'


def countdown_actions():
    owner = PACKAGE + 'CountdownEventAction'
    parent = PACKAGE + 'EventAction'
    for count in (-1, 0, 1, 2, 3):
        start = f'var r = new CountdownEventAction(Event.class,{count}); '
        yield owner, '<init>(java.lang.Class,int)', start + 'return r.handle(new Event());'
        for ticks in (1, 2, 3):
            yield owner, f'handle({SCENE}Event)', start + 'r.handle(new Event()); ' * (ticks - 1) + 'return r.handle(new Event());'
    for accepted in ('Event', 'InputEvent', 'FocusEvent'):
        setup = (f'var r = new CountdownEventAction({accepted}.class,2); var a = new Actor(); '
                 'var b = new Actor(); r.setTarget(a); ')
        yield parent, 'isActive()', setup + 'return r.isActive();'
        yield parent, 'isActive()', setup + 'r.act(0); return r.isActive();'
        for delivered in ('Event', 'InputEvent', 'FocusEvent'):
            fire = f'a.fire(new {delivered}()); '
            for active in ('true', 'false'):
                run = setup + f'r.setActive({active}); ' + fire * 2
                yield parent, 'setActive(boolean)', run + 'return r.act(0);'
            run = setup + 'r.act(1); ' + fire
            yield parent, 'act(float)', run + 'return r.act(1);'
            yield parent, 'act(float)', run + fire + 'return r.act(1);'
            yield parent, 'restart()', run + 'r.restart(); r.act(0); ' + fire + 'return r.act(0);'
            yield parent, 'restart()', run + fire + 'r.restart(); return r.isActive() || r.act(0);'
        for target in ('a', 'b', 'null'):
            yield parent, f'setTarget({ACTOR})', setup + f'r.setTarget({target}); return a.getListeners().size + 10*b.getListeners().size;'


def runnable_actions():
    owner = PACKAGE+'RunnableAction'
    start = 'var a = new Actor(); var r = new RunnableAction(); '
    setup = start + 'r.setRunnable(new MoveTask(a,3,1)); '
    yield owner, '<init>()', start + 'return r.getRunnable()==null;'
    yield owner, 'setRunnable(java.lang.Runnable)', setup + 'r.setRunnable(new MoveTask(a,7,2)); r.act(0); return a.getX();'
    yield owner, 'getRunnable()', setup + 'var callback=r.getRunnable(); r.restart(); return callback!=null && callback==r.getRunnable();'
    for times in range(1,4):
        yield owner, 'act(float)', setup + 'r.act(1); '*times + 'return a.getX();'
        yield owner, 'run()', setup + 'r.run(); '*times + 'r.act(1); return a.getX();'
    yield owner, 'act(float)', setup + 'return r.act(0) && r.act(0);'
    yield owner, 'restart()', setup + 'r.act(1); r.restart(); r.act(1); return a.getX();'
    yield owner, 'reset()', setup + 'r.act(0); r.reset(); return r.getRunnable()==null;'
    yield owner, 'reset()', setup + 'r.act(0); r.reset(); r.setRunnable(new MoveTask(a,4,1)); r.act(0); return a.getX();'
    factory = 'var a = new Actor(); var r=Actions.run(new MoveTask(a,3,1)); a.addAction(r); a.act(1); '
    for expr in ['a.getX()', 'a.hasActions()', 'r.getRunnable()==null', 'r==Actions.run(new MoveTask(a,5,1))']:
        yield PACKAGE+'Actions', 'run(java.lang.Runnable)', factory+'return '+expr+';'


def task_imports(directory):
    (directory/'fixture/MoveTask.java').write_text('''package probes;
import com.badlogic.gdx.scenes.scene2d.Actor;
public class MoveTask implements Runnable {
    private final Actor actor;
    private final float x, y;
    public MoveTask(Actor actor, float x, float y) { this.actor=actor; this.x=x; this.y=y; }
    public void run() { actor.moveBy(x,y); }
}
''')
    (directory/'move-task.ts').write_text('''export class MoveTask {
    actor:{moveBy(x:number,y:number):void};
    x:number;
    y:number;
    constructor(actor:{moveBy(x:number,y:number):void}, x:number, y:number) { this.actor=actor; this.x=x; this.y=y; }
    run() { this.actor.moveBy(this.x,this.y); }
}
''')
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.MoveTask move-task.ts\n')
    return 'import probes.MoveTask;\n', 'import {MoveTask} from "./move-task.ts";\n'
