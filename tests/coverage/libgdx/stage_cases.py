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


def fixtures():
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
            body = body.replace('new CancelChanges()', '{handle: (e: Event) => { e.cancel(); return true; }}')
            yield f'function stageCase{i}() {{ {START} {body} }}\n'
