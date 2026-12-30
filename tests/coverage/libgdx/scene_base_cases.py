"""Action bases and pools, callback listeners, Scene2D interfaces and small nested types."""
from pathlib import Path
import re
from label_cases import ts as convert

ROOT = Path(__file__).resolve().parents[3]
S = 'com.badlogic.gdx.scenes.scene2d.'
A, UI, U = S+'actions.', S+'ui.', S+'utils.'
ACTION, ACTOR, EVENT, IE = S+'Action', S+'Actor', S+'Event', S+'InputEvent'
TEMPORAL, RELATIVE, EVENT_ACTION, DELEGATE, FINISH, ACTIONS = (A+name for name in ('TemporalAction', 'RelativeTemporalAction', 'EventAction', 'DelegateAction', 'FinishableAction', 'Actions'))
CHANGE, FOCUS = U+'ChangeListener', U+'FocusListener'
CHANGED = CHANGE+'$ChangeEvent'
POOL, SUPPLIER = 'com.badlogic.gdx.utils.Pool', 'com.badlogic.gdx.utils.DefaultPool$PoolSupplier'
FILTER = UI+'TextField$TextFieldFilter'
DELAYS = 'new BaseLog().make(DelayAction.class)'
START = 'var t=new BaseLog(); var a=new Actor(); a.setSize(40,30); '
# owner: scene.c export, instance, unrelated value
TYPES = {
    ACTION: ('t.action(true)', 'a'), TEMPORAL: ('t.temporal()', 't.action(true)'), RELATIVE: ('t.relative()', 't.temporal()'),
    EVENT_ACTION: ('t.event(true)', 't.action(true)'), DELEGATE: ('t.delegate()', 't.action(true)'), FINISH: ('new DelayAction()', 'new VisibleAction()'),
    ACTIONS: ('new Actions()', 'a'), S+'EventListener': ('new ClickListener()', 'a'), S+'InputListener': ('new DragListener()', 't.change()'),
    CHANGE: ('t.change()', 't.focus()'), CHANGED: ('new ChangeEvent()', 'new FocusEvent()'), FOCUS: ('t.focus()', 't.change()'),
    S+'Stage$TouchFocus': ('new TouchFocus()', 'a'), UI+'Skin$TintedDrawable': ('new TintedDrawable()', 'a'), UI+'Table$DebugRect': ('new DebugRect()', 'new Rectangle()'),
    UI+'Styleable': ('t.label()', 'a'), U+'Disableable': ('new Selection<String>()', 'a'), U+'Cullable': ('new Group()', 'a'), U+'Layout': ('new Widget()', 'a'),
    UI+'Cell': ('new Table().add(new Actor())', 'a'), UI+'Value': ('new Fixed(3)', 'a'), UI+'Value$Fixed': ('Value.zero', 'Value.minWidth'),
    U+'ScissorStack': ('new ScissorStack()', 'a'), FILTER: ('new DigitsOnlyFilter()', 'a'), FILTER+'$DigitsOnlyFilter': ('new DigitsOnlyFilter()', 'new DefaultOnscreenKeyboard()'),
    UI+'TextField$DefaultOnscreenKeyboard': ('new DefaultOnscreenKeyboard()', 'new DigitsOnlyFilter()'),
}
NEW = [ACTION, TEMPORAL, RELATIVE, EVENT_ACTION, DELEGATE, FINISH, S+'EventListener', CHANGE, CHANGED, FOCUS, S+'Stage$TouchFocus', UI+'Skin$TintedDrawable', UI+'Table$DebugRect',
       UI+'Styleable', U+'Disableable', U+'Cullable', U+'Layout', FILTER]


def factory(made):
    return f'new BaseLog().make({made}.class)'


def simple(owner):
    return re.split(r'[.$]', owner)[-1]


def ts(body):
    text = convert(body).replace('(float)', '')
    text = re.sub(r'new Action\[\]\{([^}]*)\}', r'[\1]', text).replace('(Action)Actions', 'Actions')
    text = re.sub(r'\((?=Array[,)])', '(Gdx', text)
    text = text.replace('handle(null)', 'handle(null as any)')
    return re.sub(r'\((?:Actor|Styleable|Disableable|Cullable)\)(?=[a-z])', '', text)


def actions():
    seen = '; return t.log+t.actor(x.getActor())+t.actor(x.getTarget());'
    for done in ('true', 'false'):
        run = START + f'a.setName("a"); var x=t.action({done}); '
        yield ACTION, '<init>()', run + 'return t.actor(x.getActor())+t.actor(x.getTarget())+(x.getPool()==null);'
        yield ACTION, 'act(float)', run + 'a.addAction(x); a.act(0.25f); a.act(0.5f); return t.log+a.getActions().size;'
        yield ACTION, 'restart()', run + 'x.restart(); a.addAction(x); x.restart()' + seen
        pool = 'var p=new DefaultPool<Action>('+DELAYS+'); x.setPool(p); '
        yield ACTION, 'getPool()', run + pool + 'return x.getPool()==p;'
        yield ACTION, 'setPool('+POOL+')', run + pool + 'a.addAction(x); a.act(1); a.clearActions(); return t.log+p.getFree()+(x.getPool()==null)+(x.getActor()==null)+(x.getTarget()==null);'
        yield ACTION, 'setPool('+POOL+')', run + pool + 'x.setPool(null); a.addAction(x); a.clearActions(); return p.getFree()+t.actor(x.getActor())+t.actor(x.getTarget());'
    steps = {'whole': 'x.act(1); x.act(1); ', 'parts': 'x.act(0.25f); x.act(0.25f); x.act(0.75f); x.act(1); ', 'reverse': 'x.setReverse(true); x.act(0.25f); x.act(2); ',
             'restart': 'x.act(2); x.restart(); x.act(0.5f); ', 'finish': 'x.act(0.25f); x.finish(); x.act(0); ', 'reset': 'x.act(0.5f); x.reset(); x.act(0.25f); ',
             'curve': 'x.setInterpolation(Interpolation.pow2); x.act(0.5f); ', 'length': 'x.act(0.5f); x.setDuration(4); x.act(0.5f); ', 'time': 'x.setTime(0.75f); x.act(0.125f); '}
    tail = 'return t.log+x.isComplete()+Math.round(x.getTime()*100)+"/"+Math.round(x.getDuration()*100)+x.isReverse()+(x.getInterpolation()==null);'
    for step in steps.values():
        for args, sign in (('', ''), ('1', 'float'), ('0.5f,Interpolation.pow3', 'float,com.badlogic.gdx.math.Interpolation')):
            yield TEMPORAL, f'<init>({sign})', START + f'var x=t.temporal({args}); ' + step + tail
        yield RELATIVE, '<init>()', START + 'var x=t.relative(); x.setDuration(1); ' + step + tail
    yield FINISH, 'finish()', START + 'var x=new DelayAction(3); FinishableAction f=x; f.finish(); return x.getTime()+x.getDuration();'
    yield FINISH, 'finish()', START + 'var x=new MoveToAction(); x.setDuration(5); x.setPosition(7,8); a.addAction(x); a.act(1); FinishableAction f=x; f.finish(); a.act(0); return Math.round(a.getX())+"/"+Math.round(a.getY())+a.hasActions();'
    for done in ('true', 'false'):
        run = START + f'var x=t.event({done}); '
        fire = 'a.fire(new ChangeEvent()); a.fire(new FocusEvent()); '
        for prepare in ('', 'a.act(1); ', 'a.act(1); x.setActive(false); ', 'a.act(1); x.restart(); ', 'a.act(1); a.clearActions(); ', 'a.act(1); x.setTarget(new Actor()); '):
            for sign in ('<init>(java.lang.Class)', f'handle({EVENT})'):
                yield EVENT_ACTION, sign, run + 'a.addAction(x); ' + prepare + fire + 'a.act(1); return t.log+x.isActive()+a.getActions().size+a.getListeners().size;'
    for child in ('null', 't.action(true)', 't.action(false)'):
        for step in ('x.act(1); ', 'a.addAction(x); a.act(0.5f); ', 'a.addAction(x); x.restart(); a.act(0.5f); a.act(0.25f); ', 'x.setTarget(a); x.setActor(a); x.reset(); '):
            yield DELEGATE, '<init>()', START + f'a.setName("a"); var x=t.delegate(); Action c={child}; if(c!=null) c.setTarget(a); x.setAction(c); x.setPool(new DefaultPool<Action>('+DELAYS+')); ' + step + 'return t.log+(x.getAction()==c)+(x.getPool()==null)+a.getActions().size;'
    yield ACTIONS, '<init>()', 'var x=new Actions(); return x!=null;'
    kinds = ('DelayAction', 'MoveToAction', 'ParallelAction', 'IntAction', 'LayoutAction', 'RepeatAction')
    for kind in kinds:
        yield ACTIONS, 'ACTION_POOLS', f'var p=Actions.ACTION_POOLS.getPool({kind}.class); p.clear(); var x=Actions.action({kind}.class); var a=new Widget(); a.addAction(x); a.clearActions(); return p.getFree()+""+(p.obtain()==x);'
        yield ACTIONS, 'action(java.lang.Class)', f'var x=Actions.action({kind}.class); return (x.getPool()==Actions.ACTION_POOLS.getPool({kind}.class))+""+(x.getPool()==null)+(x.getActor()==null);'
        yield ACTIONS, f'registerAction(java.lang.Class,{SUPPLIER})', f'try {{ Actions.registerAction({kind}.class,'+factory(kind)+f'); }} catch(Exception e) {{ return e.getMessage(); }} return "accepted";'
    for kind, made in (('RelativeTemporalAction', 'MoveByAction'), ('DelegateAction', 'DelayAction')):
        run = f'var known=Actions.ACTION_POOLS; if(!known.hasPool({kind}.class)) Actions.registerAction({kind}.class,'+factory(made)+f'); var x=Actions.action({kind}.class); '
        yield ACTIONS, f'registerAction(java.lang.Class,{SUPPLIER})', run + 'var p=x.getPool(); var o=new Actor(); o.addAction(x); var before=p.getFree(); o.clearActions(); return (p.getFree()-before)+""+(p==known.getPool('+kind+'.class))+(p.obtain()==x);'
        yield ACTIONS, f'registerAction(java.lang.Class,{SUPPLIER})', run + f'Object wide=x; return wide instanceof {made};'
    yield ACTIONS, 'ACTION_POOLS', 'return Actions.ACTION_POOLS.hasPool(DelayAction.class)+""+Actions.ACTION_POOLS.hasPool(Actor.class)+Actions.ACTION_POOLS.hasPool(TemporalAction.class);'
    for kind in ('Action', 'TemporalAction'):
        yield ACTIONS, 'action(java.lang.Class)', f'try {{ Actions.action({kind}.class); }} catch(Exception e) {{ return e.getMessage(); }} return "found";'
    lists = ('', '(Action)Actions.moveTo(3,4)', '(Action)Actions.moveTo(3,4),(Action)Actions.moveBy(2,2,1)', '(Action)Actions.delay(0.5f),(Action)Actions.moveTo(3,4),(Action)Actions.sizeTo(5,6,1),(Action)Actions.moveBy(1,1)')
    for kind in ('parallel', 'sequence'):
        for items in lists:
            for steps in (1, 2, 5):
                yield ACTIONS, f'{kind}({ACTION}[])', START + f'var x=Actions.{kind}(new Action[]{{{items}}}); a.addAction(x); ' + 'a.act(0.5f); '*steps + 'return x.getActions().size+"/"+Math.round(a.getX())+"/"+Math.round(a.getY())+"/"+Math.round(a.getWidth())+a.hasActions();'


def listeners():
    focus = 'var e=new FocusEvent(); '
    for method in ('<init>()', f'changed({CHANGED},{ACTOR})', f'handle({EVENT})'):
        yield CHANGE, method, START + 'a.setName("a"); a.addListener(t.change()); var done=a.fire(new ChangeEvent()); a.fire(new Event()); a.fire(new FocusEvent()); return t.log+done;'
    yield CHANGE, f'handle({EVENT})', START + 'var l=t.change(); var e=new ChangeEvent(); e.setTarget(a); return l.handle(e)+t.log+l.handle(new Event())+t.log+l.handle(null);'
    yield CHANGE, f'changed({CHANGED},{ACTOR})', START + 'var b=new Button(new ButtonStyle()); b.setName("b"); b.addListener(t.change()); b.toggle(); b.setChecked(true); b.setChecked(false); return t.log;'
    yield CHANGED, '<init>()', START + 'var e=new ChangeEvent(); e.setTarget(a); e.cancel(); return e.isCancelled()+""+e.getBubbles()+e.isCapture()+(e.getTarget()==a);'
    for state in ('true', 'false'):
        for method, kind in ((f'keyboardFocusChanged({U}FocusListener$FocusEvent,{ACTOR},boolean)', 'keyboard'), (f'scrollFocusChanged({U}FocusListener$FocusEvent,{ACTOR},boolean)', 'scroll')):
            run = START + focus + f'e.setType(FocusEvent.Type.{kind}); e.setFocused({state}); a.setName("a"); '
            yield FOCUS, method, run + 'a.addListener(t.focus()); var done=a.fire(e); return t.log+done;'
            yield FOCUS, f'handle({EVENT})', run + 'e.setTarget(a); var l=t.focus(); return l.handle(e)+t.log+l.handle(new ChangeEvent());'
            yield FOCUS, method, run + f'var l=new PlainFocus(); l.{kind}FocusChanged(e,a,{state}); return l.handle(e)+""+e.isCancelled()+e.isHandled();'
            yield FOCUS, '<init>()', run + 'var l=new PlainFocus(); a.addListener(l); return a.fire(e)+""+e.isFocused()+a.getListeners().size;'
    yield FOCUS, f'handle({EVENT})', START + 'try { t.focus().handle(new FocusEvent()); } catch(Exception e) { return "refused"; } return "accepted";'
    yield S+'EventListener', f'handle({EVENT})', START + 'a.setName("a"); var e=new ChangeEvent(); e.setTarget(a); EventListener l=t.change(); var r=""+l.handle(e); l=t.focus(); r+=l.handle(e); l=t.input(true); return r+l.handle(e)+t.log;'
    moves = (('enter', ',int,'+ACTOR, 'b', 'enter'), ('exit', ',int,'+ACTOR, 'null', 'exit'), ('touchUp', ',int,int', '1', 'touchUp'), ('touchDragged', ',int', None, 'touchDragged'))
    for name, sign, last, kind in moves:
        method = f'{name}({IE},float,float{sign})'
        call = f'l.{name}(e,1.5f,2,3{"" if last is None else ","+last}); '
        yield S+'InputListener', method, START + 'var b=new Actor(); var e=new InputEvent(); var l=new InputListener(); ' + call + 'return e.isHandled()+""+e.isStopped()+e.isCancelled();'
        for x, y, pointer in ((5, 6, 0), (50, -3, 2)):
            yield S+'InputListener', method, START + f'a.setName("a"); a.setPosition(2,3); var e=new InputEvent(); e.setType(Type.{kind}); e.setStageX({x}); e.setStageY({y}); e.setPointer({pointer}); e.setButton(1); e.setRelatedActor(a); var l=t.input(true); e.setListenerActor(a); e.setTarget(a); return l.handle(e)+t.log;'
    drag = 'var e=new InputEvent(); e.setListenerActor(a); e.setTarget(a); '
    for x, y in ((5, 6), (39, 29), (60, 5), (-20, 4)):
        yield U+'ClickListener', f'clicked({IE},float,float)', START + drag + f'var l=t.click(); l.touchDown(e,5,5,0,0); l.touchUp(e,{x},{y},0,0); return t.log+l.getTapCount();'
    yield U+'ClickListener', f'clicked({IE},float,float)', START + drag + 'var l=new ClickListener(); l.clicked(e,1,2); return l.getTapCount()+""+l.isPressed()+e.isHandled();'
    for name in ('dragStart', 'drag', 'dragStop'):
        method = f'{name}({IE},float,float,int)'
        for x, y in ((10, 6), (30, 6), (5, 40), (-9, 5)):
            yield U+'DragListener', method, START + drag + f'var l=t.drag(); l.touchDown(e,5,5,0,0); l.touchDragged(e,{x},{y},0); l.touchDragged(e,{x+3},{y},0); l.touchUp(e,{x+3},{y+1},0,0); return t.log+l.isDragging();'
        yield U+'DragListener', method, START + drag + f'var l=new DragListener(); l.{name}(e,1,2,0); return l.isDragging()+""+Math.round(l.getDragX())+e.isHandled();'


def small():
    for kind in ('Actor', 'Group', 'Table', 'Button', 'ScrollPane', 'Label', 'Widget'):
        yield ACTOR, 'firstAscendant(java.lang.Class)', START + f'a.setName("a"); var g=new Group(); g.setName("g"); var w=new Table(); w.setName("w"); var b=new Button(new ButtonStyle()); b.setName("b"); g.addActor(w); w.addActor(b); b.addActor(a); return t.actor((Actor)a.firstAscendant({kind}.class))+t.actor((Actor)w.firstAscendant({kind}.class))+t.actor((Actor)g.firstAscendant({kind}.class));'
    yield ACTOR, 'firstAscendant(java.lang.Class)', START + 'try { a.firstAscendant(null); } catch(Exception e) { return e.getMessage(); } return "accepted";'
    for kind in ('Rectangle', 'Array', 'GlyphLayout', 'ChangeEvent'):
        yield ACTOR, 'POOLS', f'var p=Actor.POOLS.getPool({kind}.class); p.clear(); var x=Actor.POOLS.obtain({kind}.class); Actor.POOLS.free(x); return p.getFree()+""+(Actor.POOLS.obtain({kind}.class)==x);'
    yield ACTOR, 'POOLS', 'return Actor.POOLS.hasPool(Rectangle.class)+""+Actor.POOLS.hasPool(Actor.class)+Actor.POOLS.hasPool(ChangeEvent.class);'
    for call, method in (('getPool(Color.class)', 'getPool(java.lang.Class)'), ('obtain(Color.class)', 'obtain(java.lang.Class)'), ('free(new Color())', 'free(java.lang.Object)')):
        yield 'com.badlogic.gdx.utils.PoolManager', method, f'try {{ new PoolManager().{call}; }} catch(Exception e) {{ return e.getMessage(); }} return "found";'
    yield S+'Stage$TouchFocus', '<init>()', 'var f=new TouchFocus(); return f!=null;'
    yield S+'Stage$TouchFocus', 'reset()', 'var p=new DefaultPool<TouchFocus>(new BaseLog().make(TouchFocus.class)); var f=p.obtain(); f.reset(); p.free(f); return p.getFree()+""+(p.obtain()==f);'
    yield UI+'Table$DebugRect', '<init>()', 'var r=new DebugRect(); r.set(1,2,3,4); return Math.round(r.area())+"/"+Math.round(r.x)+r.contains(2,3);'
    for name in ('null', '"red"'):
        run = f'var d=new TintedDrawable(); var c=new Color(1,0,0,1); d.name={name}; d.color=c; '
        yield UI+'Skin$TintedDrawable', 'name', run + 'return d.name;'
        yield UI+'Skin$TintedDrawable', 'color', run + 'return d.color==c;'
    yield UI+'Skin$TintedDrawable', '<init>()', 'var d=new TintedDrawable(); return (d.name==null)+""+(d.color==null);'
    yield U+'ScissorStack', '<init>()', 'var s=new ScissorStack(); return (s!=null)+""+(ScissorStack.peekScissors()==null);'
    yield UI+'Value', '<init>()', START + 'var v=t.width(3); var c=new Container<Actor>(); c.setActor(a); c.prefWidth(v); return Math.round(v.get(a))+"/"+Math.round(v.get(null))+"/"+Math.round(c.getPrefWidth());'
    styles = START + 'var font=t.font(); var one=new LabelStyle(font,Color.RED); var two=new LabelStyle(font,Color.BLUE); var label=new Label("A",one); var b1=new ButtonStyle(); var b2=new ButtonStyle(); var button=new Button(b1); '
    yield UI+'Styleable', 'getStyle()', styles + 'Styleable s=(Styleable)label; Styleable b=(Styleable)button; return (s.getStyle()==one)+""+(b.getStyle()==b1);'
    yield UI+'Styleable', 'setStyle(java.lang.Object)', styles + 'Styleable s=(Styleable)label; Styleable b=(Styleable)button; s.setStyle(two); b.setStyle(b2); return (label.getStyle()==two)+""+(button.getStyle()==b2);'
    for state in ('true', 'false'):
        run = START + f'var button=new Button(new ButtonStyle()); var set=new Selection<String>(); Disableable x=(Disableable)button; Disableable y=(Disableable)set; x.setDisabled({state}); y.setDisabled({state}); '
        yield U+'Disableable', 'setDisabled(boolean)', run + 'set.choose("a"); return button.isDisabled()+""+set.isDisabled()+set.size();'
        yield U+'Disableable', 'isDisabled()', run + 'return x.isDisabled()+""+y.isDisabled();'
    yield U+'Cullable', 'setCullingArea(com.badlogic.gdx.math.Rectangle)', 'var g=new Group(); var r=new Rectangle(1,2,3,4); Cullable c=(Cullable)g; c.setCullingArea(r); var same=g.getCullingArea()==r; c.setCullingArea(null); return same+""+(g.getCullingArea()==null);'
    for owner, make in ((UI+'Widget', 't.widget()'), (UI+'WidgetGroup', 't.group()')):
        for steps in ('', 'w.validate(); ', 'w.validate(); w.invalidate(); w.validate(); ', 'w.setLayoutEnabled(false); w.validate(); ', 'w.validate(); w.setSize(20,10); w.validate(); '):
            yield owner, 'layout()', START + f'var w={make}; w.setSize(10,10); {steps}return t.log+w.needsLayout();'
        yield owner, 'layout()', f'var w=new {simple(owner)}(); w.layout(); return w.needsLayout();'
    skin = 'var skin=new Skin(); var d=new BaseDrawable(); d.setMinSize(8,9); skin.add("d",d,Drawable.class); '
    yield UI+'Image', f'setDrawable({UI}Skin,java.lang.String)', skin + 'var i=new Image(); i.setDrawable(skin,"d"); return (i.getDrawable()==d)+""+Math.round(i.getPrefWidth())+"/"+Math.round(i.getPrefHeight());'
    yield UI+'Image', f'setDrawable({UI}Skin,java.lang.String)', skin + 'var i=new Image(d); try { i.setDrawable(skin,"x"); } catch(Exception e) { return e.getMessage(); } return i.getDrawable()==d;'
    tags = 'var m=new Skin().getJsonClassTags(); '
    yield UI+'Skin', 'getJsonClassTags()', tags + 'return m.size+""+m.containsKey("Actor");'
    for kind in ('BitmapFont', 'Color', 'TintedDrawable', 'NinePatchDrawable', 'SpriteDrawable', 'TextureRegionDrawable', 'TiledDrawable', 'ButtonStyle', 'CheckBoxStyle', 'ImageButtonStyle', 'ImageTextButtonStyle',
                 'LabelStyle', 'ListStyle', 'ProgressBarStyle', 'ScrollPaneStyle', 'SelectBoxStyle', 'SliderStyle', 'SplitPaneStyle', 'TextButtonStyle', 'TextFieldStyle', 'TextTooltipStyle', 'TouchpadStyle', 'TreeStyle', 'WindowStyle'):
        yield UI+'Skin', 'getJsonClassTags()', tags + START + f'return t.same(m.get("{kind}"),{kind}.class)+""+t.same(m.get("{kind}"),Actor.class);'
    yield UI+'Skin', 'getJsonClassTags()', 'var s=new Skin(); s.getJsonClassTags().put("Mine",Color.class); s.getJsonClassTags().remove("Color"); return s.getJsonClassTags().size+""+new BaseLog().same(s.getJsonClassTags().get("Mine"),Color.class)+new Skin().getJsonClassTags().size;'
    yield UI+'Skin', 'dispose()', START + 'var s=new Skin(); s.add("a",t.held("a"),Drawable.class); s.add("c",new Color()); s.dispose(); s.dispose(); return t.log+s.has("a",Drawable.class);'
    yield UI+'Skin', 'dispose()', START + 'var s=new Skin(); s.dispose(); return t.log+(s.getAtlas()==null);'


def panes():
    make = ('var host=new AppTrace(); host.begin(); var touch=new GestureTrace(); var trace=new TextureTrace(); trace.prepare(); var view=new ViewTrace(); view.prepare(); touch.install(); ' + START +
            'a.setBounds(0,0,300,400); var batch=trace.batch(new Color()); var s=new Stage(new FitViewport(640,360),batch); var pane=new ScrollPane(a); pane.setBounds(0,0,100,100); s.addActor(pane); pane.validate(); a.addListener(t.input(true)); ')
    end = 'var out=t.log+Math.round(pane.getScrollX())+"/"+Math.round(pane.getScrollY())+pane.isPanning()+pane.isFlinging()+(s.getScrollFocus()==pane); host.end(); return out;'
    start = 'touch.at(0); s.touchDown(50,310,0,0); '
    paths = ('touch.at(20); s.touchDragged(50,305,0); s.touchUp(50,305,0,0); ',
             'touch.at(20); s.touchDragged(50,250,0); s.touchDragged(50,240,0); ',
             'touch.at(20); s.touchDragged(50,250,0); touch.at(40); s.touchUp(50,250,0,0); ',
             'touch.at(20); s.touchDragged(10,250,0); s.touchDragged(5,200,0); s.touchUp(5,200,0,0); ',
             's.touchUp(50,310,0,0); ')
    for path in paths:
        for prepare in ('', 'pane.setCancelTouchFocus(false); ', 'pane.setCancelTouchFocus(false); pane.setCancelTouchFocus(true); ', 'pane.setFlickScroll(false); ', 'pane.setScrollingDisabled(true,true); '):
            yield UI+'ScrollPane', 'setCancelTouchFocus(boolean)', make + prepare + start + path + end
    for enabled in ('true', 'false'):
        yield UI+'ScrollPane', 'cancelTouchFocus()', make + f'pane.setCancelTouchFocus({enabled}); ' + start + 'pane.cancelTouchFocus(); s.touchDragged(50,250,0); s.touchUp(50,250,0,0); ' + end
    yield UI+'ScrollPane', 'cancelTouchFocus()', make + 'pane.remove(); pane.cancelTouchFocus(); ' + end


def fixtures():
    yield from actions()
    yield from listeners()
    yield from small()
    yield from panes()


def type_checks():
    for owner in TYPES:
        yield owner, '@type', f'base{simple(owner)}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'baseCase{i}()'


def helpers(language):
    java = language == 'java'
    for owner, (value, other) in TYPES.items():
        name = simple(owner)
        if java:
            yield f'static Object base{name}Type() {{ {START} Object wide={value}; Object other={other}; return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function base{name}Type() {{ {ts(START)} const wide:unknown={ts(value)}; const other:unknown={other}; return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},other); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        if java:
            yield f'static Object baseCase{i}() {{ {body} }}\n'
            continue
        text = re.sub(r'(?<=[ (])(FinishableAction|Styleable|Disableable|Cullable|EventListener|Action) (\w+)=', r'let \2:any=', ts(body))
        text = text.replace('new Selection<String>', 'new Selection<string>').replace('Container<Actor>', 'Container')
        text = re.sub(r'DefaultPool<\w+>', 'DefaultPool<any>', text)
        text = re.sub(r'Object wide=x; return wide instanceof (\w+);', r'return ClassReflection.isInstance(\1,x);', text)
        yield f'function baseCase{i}():any {{ {text} }}\n'


JAVA = {
    'BaseLog': '''import com.badlogic.gdx.math.Interpolation;
import com.badlogic.gdx.graphics.Color;
import com.badlogic.gdx.graphics.g2d.BitmapFont;
import com.badlogic.gdx.scenes.scene2d.*;
import com.badlogic.gdx.scenes.scene2d.actions.*;
import com.badlogic.gdx.scenes.scene2d.ui.*;
import com.badlogic.gdx.scenes.scene2d.utils.*;
public class BaseLog {
    public String log = "";
    public <T> com.badlogic.gdx.utils.DefaultPool.PoolSupplier<T> make(Class<? extends T> type) {
        return () -> {
            try { return type.getConstructor().newInstance(); } catch (ReflectiveOperationException e) { throw new RuntimeException(e); }
        };
    }
    void add(String text) { log += text + ";"; }
    static String n(float value) { return "" + Math.round(value * 100); }
    public String actor(Actor value) { return value == null ? "none " : value.getName() + " "; }
    public Action action(boolean done) {
        return new Action() {
            public boolean act(float delta) { add("act " + n(delta) + actor(getTarget())); return done; }
        };
    }
    public TemporalAction temporal() { return new Timed(); }
    public TemporalAction temporal(float duration) { return new Timed(duration); }
    public TemporalAction temporal(float duration, Interpolation curve) { return new Timed(duration, curve); }
    class Timed extends TemporalAction {
        Timed() {}
        Timed(float duration) { super(duration); }
        Timed(float duration, Interpolation curve) { super(duration, curve); }
        protected void begin() { add("begin"); }
        protected void end() { add("end"); }
        protected void update(float percent) { add(n(percent)); }
    }
    public RelativeTemporalAction relative() {
        return new RelativeTemporalAction() { protected void updateRelative(float change) { add(n(change)); } };
    }
    public EventAction<ChangeListener.ChangeEvent> event(boolean done) {
        return new EventAction<ChangeListener.ChangeEvent>(ChangeListener.ChangeEvent.class) {
            public boolean handle(ChangeListener.ChangeEvent event) { add("event"); return done; }
        };
    }
    public DelegateAction delegate() {
        return new DelegateAction() {
            protected boolean delegate(float delta) {
                add("delegate " + n(delta) + (getPool() == null));
                return action == null || action.act(delta);
            }
        };
    }
    public ChangeListener change() {
        return new ChangeListener() { public void changed(ChangeEvent event, Actor actor) { add("changed " + actor(actor)); } };
    }
    public FocusListener focus() {
        return new FocusListener() {
            public void keyboardFocusChanged(FocusEvent event, Actor actor, boolean focused) { add("keyboard " + actor(actor) + focused); }
            public void scrollFocusChanged(FocusEvent event, Actor actor, boolean focused) { add("scroll " + actor(actor) + focused); }
        };
    }
    public InputListener input(boolean accept) {
        return new InputListener() {
            public boolean touchDown(InputEvent event, float x, float y, int pointer, int button) { add("down " + n(x) + "," + n(y)); return accept; }
            public void touchUp(InputEvent event, float x, float y, int pointer, int button) { add("up " + event.isTouchFocusCancel() + (event.isTouchFocusCancel() ? "" : n(x) + "," + n(y)) + pointer + button); }
            public void touchDragged(InputEvent event, float x, float y, int pointer) { add("drag " + n(x) + "," + n(y) + "," + pointer); }
            public void enter(InputEvent event, float x, float y, int pointer, Actor from) { add("enter " + n(x) + "," + n(y) + "," + pointer + actor(from)); }
            public void exit(InputEvent event, float x, float y, int pointer, Actor to) { add("exit " + n(x) + "," + n(y) + "," + pointer + actor(to)); }
        };
    }
    public ClickListener click() {
        return new ClickListener() { public void clicked(InputEvent event, float x, float y) { add("clicked " + n(x) + "," + n(y)); } };
    }
    public DragListener drag() {
        return new DragListener() {
            public void dragStart(InputEvent event, float x, float y, int pointer) { add("start " + n(x) + "," + n(y) + "," + pointer); }
            public void drag(InputEvent event, float x, float y, int pointer) { add("drag " + n(x) + "," + n(y) + "," + pointer + isDragging()); }
            public void dragStop(InputEvent event, float x, float y, int pointer) { add("stop " + n(x) + "," + n(y) + "," + pointer); }
        };
    }
    public Value width(float extra) {
        return new Value() { public float get(Actor context) { return context == null ? extra : context.getWidth() + extra; } };
    }
    public Label label() { return new Label("", new Label.LabelStyle(font(), Color.RED)); }
    public BitmapFont font() { return new BitmapFont(new BitmapFont.BitmapFontData(), new com.badlogic.gdx.graphics.g2d.TextureRegion(), false); }
    public Widget widget() { return new Widget() { public void layout() { add("layout " + n(getWidth())); } }; }
    public WidgetGroup group() { return new WidgetGroup() { public void layout() { add("layout " + n(getWidth())); } }; }
    public boolean same(Object tag, Class<?> type) { return tag == type; }
    public Held held(String name) { return new Held(this, name); }
}
''',
    'Held': '''public class Held implements com.badlogic.gdx.utils.Disposable {
    final BaseLog log; final String name;
    public Held(BaseLog log, String name) { this.log = log; this.name = name; }
    public void dispose() { log.add("dispose " + name); }
}
''',
    'PlainFocus': '''public class PlainFocus extends com.badlogic.gdx.scenes.scene2d.utils.FocusListener {}
''',
}
TS = '''
const n=(value:number)=>""+Math.round(value*100);
export class Held {
    constructor(public log:BaseLog, public name:string){}
    dispose(){ this.log.add("dispose "+this.name); }
}
function plainFocus():FocusListener { return new FocusListener(); }
export const PlainFocus:{new():FocusListener}=plainFocus as any;
export class BaseLog {
    log="";
    make(type:any):any { return ()=>ClassReflection.newInstance(type); }
    add(text:string){ this.log+=text+";"; }
    actor(value:any):string { return value==null ? "none " : value.getName()+" "; }
    action(done:boolean){
        const x=new Action();
        x.act=(delta:number)=>{ this.add("act "+n(delta)+this.actor(x.getTarget())); return done; };
        return x;
    }
    temporal(duration?:number, curve?:any){
        const x=duration===undefined ? new TemporalAction() : curve===undefined ? new TemporalAction(duration) : new TemporalAction(duration,curve);
        x.begin=()=>this.add("begin"); x.end=()=>this.add("end"); x.update=(percent:number)=>this.add(n(percent));
        return x;
    }
    relative(){ const x=new RelativeTemporalAction(); x.updateRelative=(change:number)=>this.add(n(change)); return x; }
    event(done:boolean){ const x=new EventAction(ChangeEvent); x.handle=()=>{ this.add("event"); return done; }; return x; }
    delegate(){
        const x=new DelegateAction();
        x.delegate=(delta:number)=>{ this.add("delegate "+n(delta)+(x.getPool()==null)); const child=x.getAction(); return child==null || child.act(delta); };
        return x;
    }
    change(){ const x=new ChangeListener(); x.changed=(event:any,actor:Actor)=>this.add("changed "+this.actor(actor)); return x; }
    focus(){
        const x=new FocusListener();
        x.keyboardFocusChanged=(event:any,actor:Actor,focused:boolean)=>this.add("keyboard "+this.actor(actor)+focused);
        x.scrollFocusChanged=(event:any,actor:Actor,focused:boolean)=>this.add("scroll "+this.actor(actor)+focused);
        return x;
    }
    input(accept:boolean){
        const x=new InputListener();
        x.touchDown=(event:any,a:number,b:number)=>{ this.add("down "+n(a)+","+n(b)); return accept; };
        x.touchUp=(event:any,a:number,b:number,pointer:number,button:number)=>{ this.add("up "+event.isTouchFocusCancel()+(event.isTouchFocusCancel() ? "" : n(a)+","+n(b))+pointer+button); };
        x.touchDragged=(event:any,a:number,b:number,pointer:number)=>{ this.add("drag "+n(a)+","+n(b)+","+pointer); };
        x.enter=(event:any,a:number,b:number,pointer:number,from:any)=>{ this.add("enter "+n(a)+","+n(b)+","+pointer+this.actor(from)); };
        x.exit=(event:any,a:number,b:number,pointer:number,to:any)=>{ this.add("exit "+n(a)+","+n(b)+","+pointer+this.actor(to)); };
        return x;
    }
    click(){ const x=new ClickListener(); x.clicked=(event:any,a:number,b:number)=>{ this.add("clicked "+n(a)+","+n(b)); }; return x; }
    drag(){
        const x=new DragListener();
        x.dragStart=(event:any,a:number,b:number,pointer:number)=>{ this.add("start "+n(a)+","+n(b)+","+pointer); };
        x.drag=(event:any,a:number,b:number,pointer:number)=>{ this.add("drag "+n(a)+","+n(b)+","+pointer+x.isDragging()); };
        x.dragStop=(event:any,a:number,b:number,pointer:number)=>{ this.add("stop "+n(a)+","+n(b)+","+pointer); };
        return x;
    }
    width(extra:number):Value { const x=new Value(); (x as any).get=(context:any)=>context==null ? extra : context.getWidth()+extra; return x; }
    label(){ return new Label("",new LabelStyle(this.font(),new Color(1,0,0,1))); }
    font(){ return new BitmapFont(new BitmapFontData(),new TextureRegion(),false); }
    widget(){ const x=new Widget(); x.layout=()=>this.add("layout "+n(x.getWidth())); return x; }
    group(){ const x=new WidgetGroup(); x.layout=()=>this.add("layout "+n(x.getWidth())); return x; }
    same(tag:any,type:any){ return ClassReflection.isAssignableFrom(tag,type) && ClassReflection.isAssignableFrom(type,tag); }
    held(name:string){ return new Held(this,name); }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    for name, source in JAVA.items():
        (directory/f'fixture/{name}.java').write_text('package probes;\n' + source)
    G = f'"{ROOT}/modules/gdx/'
    (directory/'bases.ts').write_text(
        f'import {{Action, Actor, ChangeEvent, ChangeListener, ClickListener, DelegateAction, DragListener, EventAction, FocusListener, InputListener, Label, RelativeTemporalAction, TemporalAction, Value, Widget, WidgetGroup}} from {G}scene.c";\n'
        f'import {{BitmapFont, BitmapFontData, LabelStyle}} from {G}records.c";\nimport {{ClassReflection, TextureRegion}} from {G}contracts.c";\nimport {{Color}} from {G}color.c";\n' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.writelines(f'probes.{name} bases.ts\n' for name in JAVA)
    java = ''.join(f'import probes.{name};\n' for name in JAVA) + ''.join(f'import {owner.replace("$", ".")};\n' for owner in NEW if owner != U+'Layout')
    return java, f'import {{{", ".join(JAVA)}}} from "./bases.ts";\nimport {{{", ".join(simple(name) for name in NEW if name != U+'Layout')}}} from {G}scene.c";\n'
