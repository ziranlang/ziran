"""Bind real Scene2D stages to the existing viewport and batch recorders."""
import viewport_cases as view
from nine_patch_cases import BATCH

P = 'com.badlogic.gdx.scenes.scene2d.'
STAGE, ACTOR, GROUP, EVENT = (P + name for name in ('Stage', 'Actor', 'Group', 'Event'))
PRE = ('var viewTrace=new ViewTrace(); viewTrace.prepare(); var trace=new TextureTrace(); '
       'var batch=trace.batch(new Color()); var v=new FitViewport(120,80); ')
START = PRE + 'var s=new Stage(v,batch); '
TREE = ('var a=new Actor(); a.setBounds(4,7,28,12); var b=new Actor(); var g=new Group(); '
        'g.setPosition(12,14); g.addActor(a); s.addActor(g); s.addActor(b); ')


def input_fixtures():
    buttons = ('var a=new Button(); a.setBounds(40,20,40,40); s.addActor(a); '
               'var l=a.getClickListener(); ')
    down = buttons + 's.touchDown(320,180,0,0); '
    for x,y,button in [(320,180,0),(320,180,1),(22,33,0),(80,80,0)]:
        yield STAGE, 'touchDown(int,int,int,int)', buttons + f'return s.touchDown({x},{y},0,{button});'
    for pointer in (0,1):
        for x in (320,620):
            move = down + f's.touchDragged({x},180,{pointer}); '
            yield STAGE, 'touchDragged(int,int,int)', move + 'return l.isPressed();'
            for button in (0,1):
                up = move + f's.touchUp({x},180,{pointer},{button}); '
                yield STAGE, 'touchUp(int,int,int,int)', up + 'return a.isChecked();'
                yield ACTOR, 'isTouchFocusListener()', up + 'return a.isTouchFocusListener();'
                yield ACTOR, 'isTouchFocusTarget()', up + 'return a.isTouchFocusTarget();'
    for method, action in [('touchCancelled(int,int,int,int)', 'touchCancelled(320,180,0,0)'),
                           ('cancelTouchFocus()', 'cancelTouchFocus()'),
                           (f'cancelTouchFocus({ACTOR})', 'cancelTouchFocus(a)'),
                           (f'cancelTouchFocus({ACTOR})', 'cancelTouchFocus(s.getRoot())'),
                           (f'cancelTouchFocusExcept({P}EventListener,{ACTOR})', 'cancelTouchFocusExcept(l,a)'),
                           (f'cancelTouchFocusExcept({P}EventListener,{ACTOR})', 'cancelTouchFocusExcept(l,s.getRoot())'),
                           ('unfocusAll()', 'unfocusAll()'), (f'unfocus({ACTOR})', 'unfocus(a)')]:
        run = down + 's.touchDragged(325,170,0); s.' + action + '; '
        yield STAGE, method, run + 'return l.isPressed();'
        yield STAGE, method, run + 'return s.touchUp(320,180,0,0);'
    pair = (down + 'var second=new Button(); second.setBounds(80,20,30,40); '
            's.addActor(second); s.touchDown(470,180,1,0); s.cancelTouchFocusExcept(l,a); ')
    yield STAGE, f'cancelTouchFocusExcept({P}EventListener,{ACTOR})', pair + 'return a.isTouchFocusTarget() && !second.isTouchFocusTarget();'
    yield STAGE, 'touchUp(int,int,int,int)', pair + 's.touchUp(470,180,1,0); s.touchUp(320,180,0,0); return a.isChecked() && !second.isChecked();'
    params = f'({P}EventListener,{ACTOR},{ACTOR},int,int)'
    focus = TREE + 'var l=new InputListener(); s.addTouchFocus(l,g,a,3,1); '
    yield STAGE, 'addTouchFocus'+params, focus + 'return g.isTouchFocusListener() && a.isTouchFocusTarget() && !a.isTouchFocusListener();'
    for fields in ('g,a,3,1', 'g,b,3,1', 'g,a,2,1', 'g,a,3,0', 'b,a,3,1'):
        yield STAGE, 'removeTouchFocus'+params, focus + f's.removeTouchFocus(l,{fields}); return a.isTouchFocusTarget();'
    for method, call in [('keyDown(int)', 'keyDown(64)'), ('keyUp(int)', 'keyUp(64)'),
                         ('keyTyped(char)', "keyTyped('X')"), ('scrolled(float,float)', 'scrolled(2,-3)'),
                         ('mouseMoved(int,int)', 'mouseMoved(320,180)'), ('mouseMoved(int,int)', 'mouseMoved(3,10)')]:
        for target in ('a', 's.getRoot()'):
            for focused in ('', 's.setKeyboardFocus(a); s.setScrollFocus(a); '):
                run = buttons + focused + f'{target}.addListener(new CancelChanges()); '
                yield STAGE, method, run + 'return s.' + call + ';'


def updates():
    pad = 'var pad=new Touchpad(3,new TouchpadStyle()); pad.setBounds(10,10,60,60); pad.validate(); s.addActor(pad); '
    for point in ('11,11','40,40','70,40'):
        yield 'hit(float,float,boolean)', pad + f'return s.hit({point},true)==pad;'
    for delta in ('','0.25f','1'):
        setup = TREE + 'viewTrace.desktop(); a.addAction(Actions.moveBy(30,0,1)); '
        yield ('act(float)' if delta else 'act()'), setup + f's.act({delta}); viewTrace.restore(); return a.getX();'
    hover = ('viewTrace.desktop(); var a=new Button(); a.setBounds(40,20,40,40); s.addActor(a); '
             's.mouseMoved(320,180); s.act(0); ')
    for edit in ('', 'a.moveBy(60,0);', 's.mouseMoved(85,65);'):
        yield 'act(float)', hover + edit + 's.act(0); viewTrace.restore(); return a.isOver();'
    for axis in ('x','y','width','height'):
        yield f'calculateScissors({view.RECT},{view.RECT})', ('var r=new Rectangle(); '
            's.calculateScissors(new Rectangle(3,8,11,20),r); return r.'+axis+';')
    for enabled in ('true','false'):
        run = f's.setActionsRequestRendering({enabled}); '
        yield 'getActionsRequestRendering()', run + 'return s.getActionsRequestRendering();'
        yield 'setActionsRequestRendering(boolean)', run + 'return s.getActionsRequestRendering();'
        yield 'isDebugAll()', f's.setDebugAll({enabled}); return s.isDebugAll();'
        for name in ('All','UnderMouse','ParentUnderMouse','TableUnderMouse'):
            method = 'setDebug'+name
            yield method+'(boolean)', TREE + f'a.setDebug(true); s.{method}(true); s.{method}({enabled}); return a.getDebug();'
    for mode in ('cell','none'):
        yield f'setDebugTableUnderMouse({P}ui.Table$Debug)', TREE + 'a.setDebug(true); s.setDebugTableUnderMouse(Debug.all); ' + f's.setDebugTableUnderMouse(Debug.{mode}); return a.getDebug();'
    yield 'getDebugColor()', 'return s.getDebugColor().a;'
    yield 'getDebugColor()', 'var c=s.getDebugColor(); c.r=0.75f; return s.getDebugColor().r;'
    yield 'dispose()', TREE + 's.setKeyboardFocus(a); s.dispose(); return a.getStage()==null && s.getKeyboardFocus()==null && s.getActors().size==0;'


def fixtures():
    for method, body in updates():
        yield STAGE, method, body
    yield from input_fixtures()
    ctor = f'<init>({view.VIEW},{BATCH})'
    for expr in ('v.getScreenWidth()', 'v.getScreenHeight()', 's.getRoot().getStage()==s', 'viewTrace.log'):
        yield STAGE, ctor, 'return '+expr+';'
    for method, expr in [('getRoot()', 's.getRoot()==g.getParent()'), ('getActors()', 's.getActors().get(1)==b'),
                         ('getWidth()', 's.getWidth()'), ('getHeight()', 's.getHeight()'), ('getBatch()', 's.getBatch()==batch'),
                         ('getCamera()', 's.getCamera()==v.getCamera()'), ('getViewport()', 's.getViewport()==v'),
                         (f'addActor({ACTOR})', 's.getActors().size')]:
        yield STAGE, method, TREE + 'return '+expr+';'
    yield STAGE, f'setViewport({view.VIEW})', 'var q=new FitViewport(57,91); s.setViewport(q); return s.getWidth();'
    yield STAGE, f'setRoot({GROUP})', TREE + 's.setRoot(g); return g.getParent()==null && s.getActors().get(0)==a;'
    yield STAGE, f'addAction({P}Action)', 'var action=Actions.moveBy(3,8); s.addAction(action); s.getRoot().act(1); return s.getRoot().getX();'
    for capture in ('','Capture'):
        suffix = capture + 'Listener'
        setup = f'var l=new InputListener(); s.add{suffix}(l); '
        for op in ('add', 'remove'):
            yield STAGE, f'{op}{suffix}({P}EventListener)', setup + f'return s.{op}{suffix}(l);'
    for change in ('', 'g.remove();', 's.getRoot().clearChildren();', 's.getRoot().addActor(a); g.remove();'):
        yield ACTOR, 'getStage()', TREE + change + 'return a.getStage()==s;'
    yield EVENT, 'getStage()', TREE + 'var e=new Event(); a.fire(e); return e.getStage()==s;'
    yield EVENT, f'setStage({STAGE})', 'var e=new Event(); e.setStage(s); return e.getStage()==s;'
    for kind in ('Keyboard','Scroll'):
        setter, getter = 'set'+kind+'Focus', 'get'+kind+'Focus()'
        pre = TREE + f's.{setter}(a); '
        for edit in ('', 'a.addListener(new CancelChanges());', 'b.addListener(new CancelChanges());'):
            yield STAGE, f'{setter}({ACTOR})', pre + edit + f'return s.{setter}(b);'
            yield STAGE, getter, pre + edit + f's.{setter}(b); return s.{getter}==a;'
        for edit in ('', 'g.remove();', 's.getRoot().removeActor(g,false);', 's.addActor(a);', 's.getRoot().clearChildren();'):
            yield ACTOR, f'has{kind}Focus()', pre + edit + f'return a.has{kind}Focus();'
        for method,call in [(f'unfocus({ACTOR})','unfocus(g)'), ('unfocusAll()', 'unfocusAll()'), ('clear()', 'clear()')]:
            yield STAGE, method, pre + f's.{call}; return s.{getter}==null;'
    for edit in ('', 's.getRoot().setPosition(8,9);', 'a.setVisible(false);'):
        for x,y in [(16,21), (39,27), (56,71)]:
            yield STAGE, 'hit(float,float,boolean)', TREE + edit + f'return s.hit({x},{y},true)==a;'
    for owner, receiver, names in [(STAGE,'s',('screenToStageCoordinates','stageToScreenCoordinates')),
                                    (ACTOR,'a',('screenToLocalCoordinates','localToScreenCoordinates'))]:
        for name in names:
            for axis in ('x','y'):
                for x,y in ((0,0),(55,34),(320,180)):
                    yield owner, f'{name}({view.M}Vector2)', TREE + f'var p=new Vector2({x},{y}); {receiver}.{name}(p); return p.{axis};'
    for axis in ('x','y'):
        yield STAGE, f'toScreenCoordinates({view.M}Vector2,{view.MATRIX})', f'var p=new Vector2(16,23); s.toScreenCoordinates(p,new Matrix4()); return p.{axis};'


def type_checks():
    yield STAGE, '@type', 'stageType()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'stageCase{i}()'


def helpers(language):
    if language == 'java':
        yield (f'static Object stageType() {{ {START} Object wide=s; Object other=v; '
               'if (!(wide instanceof Stage) || other instanceof Stage) return false; '
               'var alias=(Stage)wide; alias.addActor(new Actor()); return s.getActors().size==1; }\n')
    else:
        yield (f'function stageType() {{ {START} const wide:unknown=s; '
               'if (!ClassReflection.isInstance(Stage,wide) || ClassReflection.isInstance(Stage,v)) return false; '
               'const alias=wide as Stage; alias.addActor(new Actor()); return s.getActors().size==1; }\n')
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object stageCase{i}() {{ {START} {body} }}\n'
        else:
            body = body.replace('0.25f','0.25').replace('0.75f','0.75')
            body = body.replace('new CancelChanges()', '{handle: (e: Event) => { e.cancel(); return true; }}')
            yield f'function stageCase{i}() {{ {START} {body} }}\n'
