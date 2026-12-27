"""Scene2D pointer state, drag coordinates and actor event propagation."""

PKG = 'com.badlogic.gdx.scenes.scene2d.'
ACTOR, GROUP, EVENT, INPUT, LISTENER, BASE = (PKG + n for n in (
    'Actor', 'Group', 'Event', 'InputEvent', 'EventListener', 'InputListener'))
DRAG, CLICK, PAYLOAD = (PKG + 'utils.' + n for n in ('DragListener', 'ClickListener', 'DragAndDrop$Payload'))
OWNERS = (BASE, DRAG, CLICK, PAYLOAD)
CLASSES = ('InputListener', 'DragListener', 'ClickListener', 'Payload')
IMPORTS = [(name.replace('$', '.'), 'scene.c') for name in (*OWNERS, ACTOR, GROUP, EVENT, INPUT, INPUT + '.Type')]
DOWN = f'touchDown({INPUT},float,float,int,int)'
UP = f'touchUp({INPUT},float,float,int,int)'
MOVE = f'touchDragged({INPUT},float,float,int)'
EVENT_SETUP = ('var e = new InputEvent(); e.setStageX(29); e.setStageY(-3); e.setTouchFocus(false); '
               'var a = new Actor(); a.setBounds(4,2,12,8); e.setListenerActor(a); ')


def pointer_cases():
    for name, owner in [('ClickListener', CLICK), ('DragListener', DRAG)]:
        setup = EVENT_SETUP + f'var p = new {name}(); '
        for key in ('Button', 'TapSquareSize', 'TouchDownX', 'TouchDownY'):
            yield owner, '<init>()', setup + f'return p.get{key}();'
        for key, typ, value in [('Button', 'int', 3), ('TapSquareSize', 'float', 7)]:
            yield owner, f'set{key}({typ})', setup + f'p.set{key}({value}); return p.get{key}();'
            yield owner, f'get{key}()', setup + f'p.set{key}({value}); return p.get{key}();'
        for button, pointer, actual in [(0,0,1), (0,0,0), (-1,0,1), (2,1,3)]:
            state = setup + f'p.setButton({button}); '
            yield owner, DOWN, state + f'return p.touchDown(e,2,3,{pointer},{actual}) ? 1 : 0;'
        down = setup + 'p.touchDown(e,2,3,0,0); '
        yield owner, DOWN, down + 'return p.touchDown(e,9,8,1,1) ? 1 : 0;'
        for axis in 'XY':
            yield owner, 'getTouchDown' + axis + '()', down + f'return p.getTouchDown{axis}();'
        if owner == DRAG:
            for axis in 'XY':
                yield owner, f'getStageTouchDown{axis}()', down + f'e.setStage{axis}(0); return p.getStageTouchDown{axis}();'
            for x, y, pointer in [(16,3,0),(17,3,0),(2,-12,0),(18,19,1)]:
                for method in [MOVE,'isDragging()']:
                    yield owner, method, down + f'p.touchDragged(e,{x},{y},{pointer}); return p.isDragging() ? 1 : 0;'
            drag = down + 'p.touchDragged(e,17,5,0); '
            for method in ('DragStartX','DragStartY','DragX','DragY','DeltaX','DeltaY','DragDistance'):
                for edit in ('', 'p.touchDragged(e,20,9,0); '):
                    yield owner, f'get{method}()', drag + edit + f'return p.get{method}();'
            for axis in 'XY':
                yield owner, f'setDragStart{axis}(float)', drag + f'p.setDragStart{axis}(-4); return p.getDragDistance();'
            for pointer, button in [(0,1),(0,0),(1,0)]:
                yield owner, UP, drag + f'p.touchUp(e,17,5,{pointer},{button}); return p.isDragging() ? 1 : 0;'
            yield owner, 'cancel()', drag + 'p.cancel(); return p.touchDown(e,2,3,0,0) ? 1 : 0;'
            continue
        yield owner, '<init>(int)', 'return new ClickListener(2).getButton();'
        for key in ('PressedButton','PressedPointer'):
            for edit in ('', 'p.touchDown(e,1,2,7,9); '):
                yield owner, f'get{key}()', setup + edit + f'return p.get{key}();'
        for x, y in [(15,3),(16,3),(1,-11),(-10,4),(3,4)]:
            yield owner, 'inTapSquare(float,float)', down + f'return p.inTapSquare({x},{y}) ? 1 : 0;'
            yield owner, f'isOver({ACTOR},float,float)', down + f'return p.isOver(a,{x},{y}) ? 1 : 0;'
            yield owner, MOVE, down + f'p.touchDragged(e,{x},{y},0); return p.isPressed() ? 1 : 0;'
        for edit in ('', 'p.invalidateTapSquare(); ', 'p.touchDragged(e,27,3,0); '):
            yield owner, 'inTapSquare()', down + edit + 'return p.inTapSquare() ? 1 : 0;'
            yield owner, 'isPressed()', down + edit + 'return p.isPressed() ? 1 : 0;'
        yield owner, 'invalidateTapSquare()', down + 'p.invalidateTapSquare(); return p.getTouchDownY();'
        yield owner, 'cancel()', down + 'p.cancel(); p.touchUp(e,2,3,0,0); return p.getTapCount();'
        for method in ('enter', 'exit'):
            for pointer in (-1, 1):
                edit = 'p.enter(e,1,2,-1,null); ' if method == 'exit' else ''
                event = edit + f'p.{method}(e,1,2,{pointer},null); '
                yield owner, f'{method}({INPUT},float,float,int,{ACTOR})', setup + event + 'return p.isOver() ? 1 : 0;'
                yield owner, 'isOver()', down + 'p.cancel(); ' + event + 'p.touchUp(e,2,3,0,0); return p.isOver() ? 1 : 0;'
        for x, pointer, button in [(2,0,0),(20,0,0),(3,0,1),(4,1,0)]:
            yield owner, UP, down + f'p.touchUp(e,{x},3,{pointer},{button}); return p.getTapCount();'
        for interval in ('-1', '300'):
            pair = down + f'p.setTapCountInterval({interval}); p.touchUp(e,2,3,0,0); p.touchDown(e,2,3,0,0); p.touchUp(e,2,3,0,0); '
            yield owner, 'setTapCountInterval(float)', pair + 'return p.getTapCount();'
            yield owner, 'getTapCount()', pair + 'return p.getTapCount();'
        yield owner, 'setTapCount(int)', setup + 'p.setTapCount(43); return p.getTapCount();'
        yield owner, 'visualPressedDuration', 'return ClickListener.visualPressedDuration;'
        yield owner, 'isVisualPressed()', down + 'p.setVisualPressed(false); return p.isVisualPressed() ? 1 : 0;'
        yield owner, 'setVisualPressed(boolean)', down + 'p.touchUp(e,1,2,0,0); p.setVisualPressed(false); return p.isVisualPressed() ? 1 : 0;'


def dispatch_cases():
    setup = EVENT_SETUP + 'var p = new InputListener(); '
    yield BASE, '<init>()', setup + 'return p.handle(new Event()) ? 1 : 0;'
    for method, types, values in [('keyDown','int','9'), ('keyUp','int','9'), ('keyTyped','char',"'k'"),
                                   ('touchDown','float,float,int,int','1,2,0,0'), ('mouseMoved','float,float','1,2'),
                                   ('scrolled','float,float,float,float','1,2,3,4')]:
        yield BASE, f'{method}({INPUT},{types})', setup + f'return p.{method}(e,{values}) ? 1 : 0;'
    for kind in ('keyDown','keyUp','keyTyped','touchDown','touchUp','touchDragged','mouseMoved','enter','exit','scrolled'):
        yield BASE, f'handle({EVENT})', setup + f'e.setType(Type.{kind}); return p.handle(e) ? 1 : 0;'
    for capture in ('','Capture'):
        start = setup + f'a.add{capture}Listener(p); '
        yield ACTOR, f'add{capture}Listener({LISTENER})', start + f'return a.add{capture}Listener(p) ? 1 : 0;'
        yield ACTOR, f'get{capture}Listeners()', start + f'return a.get{capture}Listeners().size;'
        yield ACTOR, f'get{capture}Listeners()', start + f'a.get{capture}Listeners().clear(); return a.remove{capture}Listener(p) ? 1 : 0;'
        for action in ('add', 'remove'):
            yield ACTOR, f'{action}{capture}Listener({LISTENER})', start + f'try {{ a.{action}{capture}Listener(null); return 0; }} catch (Exception ex) {{ return 1; }}'
        for edit in ('', f'a.remove{capture}Listener(p); '):
            yield ACTOR, f'remove{capture}Listener({LISTENER})', start + edit + f'return a.remove{capture}Listener(p) ? 1 : 0;'
        for clear in ('clear', 'clearListeners'):
            yield ACTOR, clear + '()', start + f'a.{clear}(); return a.get{capture}Listeners().size;'
    tree = (EVENT_SETUP + 'var g = new Group(); g.setPosition(3,1); g.addActor(a); '
            'var b = new DragListener(); var c = new DragListener(); var d = new DragListener(); '
            'g.addCaptureListener(b); a.addListener(c); g.addListener(d); e.setType(Type.touchDown); e.setButton(0); ')
    for bubbles in ('true', 'false'):
        fire = tree + f'e.setBubbles({bubbles}); a.fire(e); '
        for check in ('e.isHandled() ? 1 : 0','e.getTarget() == a ? 1 : 0','e.getListenerActor() == g ? 1 : 0',
                      'b.getTouchDownX()', 'c.getTouchDownX()', 'd.getTouchDownX()', 'c.getTouchDownY()'):
            yield ACTOR, f'fire({EVENT})', fire + f'return {check};'
    for capture in ('true', 'false'):
        test = tree + f'e.setTarget(a); var notified = g.notify(e,{capture}); '
        for check in ('e.isCapture() ? 1 : 0','b.getTouchDownX()','d.getTouchDownX()'):
            yield ACTOR, f'notify({EVENT},boolean)', test + f'return {check};'
    yield ACTOR, f'notify({EVENT},boolean)', tree + 'try { var notified = a.notify(e,true); return 0; } catch (Exception ex) { return 1; }'
    for flag in ('', 'true', 'false'):
        for check in ('g.getListeners().size', 'g.getCaptureListeners().size', 'a.getParent() == null ? 1 : 0'):
            yield GROUP, 'clear(boolean)' if flag else 'clear()', tree + f'g.clear({flag}); return {check};'


def fixtures():
    yield from pointer_cases()
    yield from dispatch_cases()
    new = 'var v = new Payload(); var a = new Actor(); '
    for field in ('DragActor','InvalidDragActor','ValidDragActor','Object'):
        yield PAYLOAD, '<init>()', new + f'return v.get{field}() == null ? 1 : 0;'
        typ = 'java.lang.Object' if field == 'Object' else ACTOR
        for sig in (f'get{field}()', f'set{field}({typ})'):
            yield PAYLOAD, sig, new + f'v.set{field}(a); return v.get{field}() == a ? 1 : 0;'


def cases():
    for i, (name, signature, _) in enumerate(fixtures()):
        yield name, signature, f'listenerCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object listenerCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('var ', 'const ').replace('catch (Exception ', 'catch (')
            yield f'function listenerCase{i}() {{ {body} }}\n'
