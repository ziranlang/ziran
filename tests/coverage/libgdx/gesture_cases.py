"""Gestures, drag and drop, and edge scrolling with controlled event times."""
from pathlib import Path
from label_cases import UI, ts as convert
from draw_cases import TEXT

ROOT = Path(__file__).resolve().parents[3]
S = 'com.badlogic.gdx.scenes.scene2d.'
DETECTOR = 'com.badlogic.gdx.input.GestureDetector'
LISTENER, ADAPTER = DETECTOR+'$GestureListener', DETECTOR+'$GestureAdapter'
GESTURE, DROP, EDGE = S+'utils.ActorGestureListener', S+'utils.DragAndDrop', S+'utils.DragScrollListener'
SOURCE, TARGET, PAYLOAD = DROP+'$Source', DROP+'$Target', DROP+'$Payload'
ACTOR, EVENT, V2 = S+'Actor', S+'InputEvent', 'com.badlogic.gdx.math.Vector2'
IMPORTS = [(DETECTOR, 'game.c'), (ADAPTER, 'game.c'), (LISTENER, 'game.c'), (GESTURE, 'scene.c'), (DROP, 'scene.c'), (EDGE, 'scene.c'), (SOURCE, 'scene.c'), (TARGET, 'scene.c')]
FLOAT = 'touchDown(float,float,int,int)', 'touchDragged(float,float,int)', 'touchUp(float,float,int,int)'
INT = 'touchDown(int,int,int,int)', 'touchDragged(int,int,int)', 'touchUp(int,int,int,int)'
BEGIN = 'var host=new AppTrace(); host.begin(); var touch=new GestureTrace(); touch.install(); var log=touch.log; '
START = BEGIN + 'var d=new GestureDetector(touch); '
END = 'host.end(); return touch.log;'


def ts(body):
    return convert(body).replace('(float)', '')


def down(x, y, pointer=0, button=0, cast=''):
    return f'touch.add(d.touchDown({cast}{x},{cast}{y},{pointer},{button})); '


def drag(x, y, pointer=0, cast=''):
    return f'touch.add(d.touchDragged({cast}{x},{cast}{y},{pointer})); '


def up(x, y, pointer=0, button=0, cast=''):
    return f'touch.add(d.touchUp({cast}{x},{cast}{y},{pointer},{button})); '


def at(millis):
    return f'touch.at({millis}); '


def detectors():
    tap = down(10, 20) + up(12, 21)
    paths = {
        'tap': tap, 'taps': tap*3, 'far': tap + down(90, 20) + up(90, 20), 'button': tap + down(10, 20, 0, 1) + up(10, 20, 0, 1),
        'pan': at(0) + down(10, 20) + at(16) + drag(15, 21) + at(32) + drag(45, 50) + at(48) + drag(60, 40) + at(60) + up(66, 44),
        'slow': at(0) + down(0, 0) + ''.join(at(20*i) + drag(9*i, 5*i) for i in range(1, 14)) + at(280) + up(130, 70),
        'same': at(5) + down(0, 0) + drag(40, 0) + drag(80, 0) + up(90, 0),
        'pinch': down(10, 20) + down(60, 20, 1) + drag(5, 20) + drag(80, 25, 1) + up(80, 25, 1) + at(20) + drag(9, 40) + at(40) + up(9, 44),
        'first': down(10, 20) + down(60, 20, 1) + up(10, 20) + at(30) + drag(66, 30, 1) + at(40) + up(70, 30, 1),
        'third': down(1, 2, 2) + drag(1, 2, 2) + up(1, 2, 2),
        'second': 'touch.held=true; ' + down(3, 4) + drag(8, 9) + up(8, 9),
    }
    for accept in ('true', 'false'):
        for body in paths.values():
            for method in FLOAT:
                yield DETECTOR, method, START + f'touch.accept={accept}; ' + body.replace('10,', '10.5f,') + END
            for method in INT:
                yield DETECTOR, method, START + f'touch.accept={accept}; ' + body + END
    for ctor, args in ((f'<init>({LISTENER})', 'touch'), (f'<init>(float,float,float,float,{LISTENER})', '6,-1,1,0.02f,touch'),
                       (f'<init>(float,float,float,float,float,{LISTENER})', '40,3,0.4f,1,0.02f,touch')):
        make = BEGIN + f'var d=new GestureDetector({args}); '
        for body in (paths['taps'], paths['pan'], down(0, 0) + up(9, 2), down(0, 0) + up(2, 9)):
            yield DETECTOR, ctor, make + body + END
        yield DETECTOR, ctor, BEGIN + f'try {{ new GestureDetector({args.replace("touch", "null")}); }} catch(Exception e) {{ host.end(); return e.getMessage(); }} host.end(); return "accepted";'
    for setup, method in (('d.setTapSquareSize(3);', 'setTapSquareSize(float)'), ('d.setTapRectangleSize(3,40);', 'setTapRectangleSize(float,float)'), ('d.setTapRectangleSize(40,3);', 'setTapRectangleSize(float,float)'),
                          ('d.setTapCountInterval(-1);', 'setTapCountInterval(float)'), ('d.setMaxFlingDelay(10000000L);', 'setMaxFlingDelay(long)')):
        for body in (paths['taps'], paths['pan'], down(0, 0) + up(9, 2), down(0, 0) + up(2, 9)):
            yield DETECTOR, method, START + setup + body + END
    for op, method in (('d.cancel();', 'cancel()'), ('d.reset();', 'reset()'), ('d.invalidateTapSquare();', 'invalidateTapSquare()'), ('touch.add(d.touchCancelled(1,2,0,0));', 'touchCancelled(int,int,int,int)')):
        yield DETECTOR, method, START + at(0) + down(10, 20) + op + at(20) + drag(60, 20) + 'touch.add(d.isPanning()); ' + at(40) + up(60, 20) + END
        yield DETECTOR, method, START + at(0) + down(10, 20) + drag(60, 20) + op + 'touch.add(d.isPanning()); ' + up(60, 20) + tap + END
    for seconds, expect in (('-1', ''), ('1000000000', '')):
        yield DETECTOR, 'isLongPressed(float)', START + f'touch.add(d.isLongPressed({seconds})); ' + down(1, 2) + f'touch.add(d.isLongPressed({seconds})); ' + up(1, 2) + f'touch.add(d.isLongPressed({seconds})); ' + END
        for method in ('isLongPressed()', 'setLongPressSeconds(float)'):
            yield DETECTOR, method, START + down(1, 2) + f'd.setLongPressSeconds({seconds}); touch.add(d.isLongPressed()); d.reset(); touch.add(d.isLongPressed()); ' + END
    yield DETECTOR, 'isPanning()', START + 'touch.add(d.isPanning()); ' + down(0, 0) + drag(50, 0) + 'touch.add(d.isPanning()); ' + up(50, 0) + 'touch.add(d.isPanning()); ' + END
    # Every callback reaches a user listener with the same arguments.
    for name, params, key in (('touchDown', 'float,float,int,int', 'tap'), ('tap', 'float,float,int,int', 'taps'), ('pan', 'float,float,float,float', 'pan'), ('panStop', 'float,float,int,int', 'pan'),
                              ('fling', 'float,float,int', 'pan'), ('zoom', 'float,float', 'pinch'), ('pinch', f'{V2},{V2},{V2},{V2}', 'pinch'), ('pinchStop', '', 'pinch')):
        yield LISTENER, f'{name}({params})', START + paths[key] + END
    for name, params, args in (('touchDown', 'float,float,int,int', '1,2,0,0'), ('tap', 'float,float,int,int', '1,2,1,0'), ('longPress', 'float,float', '1,2'), ('pan', 'float,float,float,float', '1,2,3,4'),
                               ('panStop', 'float,float,int,int', '1,2,0,0'), ('fling', 'float,float,int', '1,2,0'), ('zoom', 'float,float', '1,2'), ('pinch', f'{V2},{V2},{V2},{V2}', 'new Vector2(1,2),new Vector2(3,4),new Vector2(5,6),new Vector2(7,8)')):
        yield ADAPTER, f'{name}({params})', f'var a=new GestureTrace().plain(); return a.{name}({args});'
    yield ADAPTER, 'pinchStop()', BEGIN + 'var d=new GestureDetector(touch.plain()); ' + paths['pinch'] + END
    yield ADAPTER, '<init>()', BEGIN + 'var d=new GestureDetector(touch.plain()); ' + paths['pan'] + END
    press = 'var trace=new AppTrace(); var touch=new GestureTrace(); trace.stopAfter={stop}; trace.run(new PressScript(trace,touch,{moved},{accept})); return trace.log+touch.log;'
    for moved in ('true', 'false'):
        for accept in ('true', 'false'):
            yield LISTENER, 'longPress(float,float)', press.format(stop=1, moved=moved, accept=accept)


def actors():
    scene = 'var host=new AppTrace(); host.begin(); ' + TEXT + 'var touch=new GestureTrace(); touch.install(); var owner=new Actor(); owner.setBounds(20,10,60,50); s.addActor(owner); var g=new GestureLog(); owner.addListener(g); '
    turned = scene + 'owner.setScale(2,0.5f); owner.setRotation(90); owner.setOrigin(4,6); '
    end = 'host.end(); return g.log;'

    def send(kind, x, y, pointer=0, focus='false', name='e'):
        return (f'var {name}=new InputEvent(); {name}.setType(Type.{kind}); {name}.setTouchFocus({focus}); {name}.setStageX({x}); {name}.setStageY({y}); '
                f'{name}.setPointer({pointer}); owner.fire({name}); g.add({name}.isHandled()); ')
    tap = send('touchDown', 30, 40) + send('touchUp', 31, 41, name='f')
    pan = at(0) + send('touchDown', 30, 40) + at(16) + send('touchDragged', 60, 55, name='f') + at(32) + send('touchDragged', 75, 45, name='h') + at(48) + send('touchUp', 78, 40, name='i')
    pinch = send('touchDown', 30, 40) + send('touchDown', 50, 40, 1, name='f') + send('touchDragged', 25, 38, name='h') + send('touchUp', 52, 40, 1, name='i')
    arrived = {'tap': (tap, 'float,float,int,int'), 'touchDown': (tap, 'float,float,int,int'), 'touchUp': (tap, 'float,float,int,int'), 'pan': (pan, 'float,float,float,float'), 'fling': (pan, 'float,float,int'),
               'panStop': (pan, 'float,float,int,int'), 'zoom': (pinch, 'float,float'), 'pinch': (pinch, f'{V2},{V2},{V2},{V2}')}
    for start in (scene, turned):
        for name, (body, params) in arrived.items():
            yield GESTURE, f'{name}({EVENT},{params})', start + body + end
    yield GESTURE, f'longPress({ACTOR},float,float)', scene + 'return host.finish(g.longPress(owner,1,2));'
    for body in (tap, pan, pinch):
        yield GESTURE, '<init>(float,float,float,float)', scene.replace('new GestureLog()', 'new GestureLog(3,0.4f,1,0.01f)') + body + end
        yield GESTURE, '<init>()', scene + body + end
    handle = f'handle({S}Event)'
    for kind in ('mouseMoved', 'enter', 'exit', 'scrolled', 'keyDown', 'keyTyped'):
        yield GESTURE, handle, scene + send(kind, 30, 40) + end
    yield GESTURE, handle, scene + 'g.add(g.handle(new Event())); ' + end
    # Losing touch focus resets the detector instead of ending the gesture.
    screen = 'var p=s.stageToScreenCoordinates(new Vector2(30,40)); var q=s.stageToScreenCoordinates(new Vector2(70,50)); '
    press = screen + 'g.add(s.touchDown((int)p.x,(int)p.y,0,0)); '
    for finish in ('g.add(s.touchUp((int)p.x,(int)p.y,0,0)); ', 's.cancelTouchFocus(); ', 'g.add(s.touchDragged((int)q.x,(int)q.y,0)); s.cancelTouchFocus(); g.add(s.touchUp((int)q.x,(int)q.y,0,0)); '):
        yield GESTURE, handle, scene + press + finish + end
        yield GESTURE, 'getTouchDownTarget()', scene + 'g.add(g.getTouchDownTarget()==null); ' + press + 'g.add(g.getTouchDownTarget()==owner); ' + finish + 'g.add(g.getTouchDownTarget()==null); ' + end
    yield GESTURE, 'getGestureDetector()', scene + 'g.getGestureDetector().setTapSquareSize(1); ' + tap + 'g.add(g.getGestureDetector()==g.getGestureDetector()); ' + end


def drops():
    scene = (TEXT + 'var drop=new DragAndDrop(); drop.setDragTime(0); var log=new DropLog(); var from=new Actor(); from.setBounds(5,5,20,20); s.addActor(from); '
             'var to=new Group(); to.setBounds(60,30,40,40); s.addActor(to); var source=log.source("s",from); var target=log.target("t",to); ')
    ready = scene + 'drop.addSource(source); drop.addTarget(target); '

    def move(kind, x, y, pointer=0, name='p', button=',0'):
        tail = button if kind != 'touchDragged' else ''
        return f'var {name}=s.stageToScreenCoordinates(new Vector2({x},{y})); s.{kind}((int){name}.x,(int){name}.y,{pointer}{tail}); '
    lift = move('touchDown', 10, 10) + move('touchDragged', 40, 20, name='q')
    over = lift + move('touchDragged', 80, 50, name='r')
    let = move('touchUp', 80, 50, name='u')
    place = 'log.place(drop,s); '
    end = 'return log.log;'
    for owner, method in ((DROP, f'addSource({SOURCE})'), (DROP, f'addTarget({TARGET})'), (SOURCE, f'dragStart({EVENT},float,float,int)'), (SOURCE, f'drag({EVENT},float,float,int)'),
                          (SOURCE, f'dragStop({EVENT},float,float,int,{PAYLOAD},{TARGET})'), (TARGET, f'drag({SOURCE},{PAYLOAD},float,float,int)'), (TARGET, f'drop({SOURCE},{PAYLOAD},float,float,int)'),
                          (TARGET, f'reset({SOURCE},{PAYLOAD})')):
        for accept in ('true', 'false'):
            yield owner, method, ready + f'log.accept={accept}; ' + over + place + let + place + end
    yield SOURCE, f'drag({EVENT},float,float,int)', ready + 'source=new PlainSource(from); drop.clear(); drop.addSource(source); ' + over + place + let + place + end
    yield TARGET, f'reset({SOURCE},{PAYLOAD})', ready + over + move('touchDragged', 30, 60, name='v') + place + move('touchUp', 30, 60, name='w') + end
    yield DROP, '<init>()', scene + 'drop=new DragAndDrop(); return drop.getDragTime()+","+drop.isDragging()+","+drop.isDragValid()+","+(drop.getDragSource()==null)+(drop.getDragPayload()==null)+(drop.getDragActor()==null);'
    for expr, method in (('drop.getDragSource()==source', 'getDragSource()'), ('drop.getDragPayload()==log.payload', 'getDragPayload()'), ('drop.isDragging()', 'isDragging()'),
                         ('drop.isDragValid()', 'isDragValid()'), ('drop.getDragActor()==log.actor', 'getDragActor()')):
        yield DROP, method, ready + over + f'log.add(""+({expr})); ' + end
    for expr, method in (('drop.isDragging()', 'isDragging()'), ('drop.isDragValid()', 'isDragValid()'), ('drop.getDragActor()==null', 'getDragActor()'), ('drop.getDragPayload()==null', 'getDragPayload()'), ('drop.getDragSource()==null', 'getDragSource()')):
        yield DROP, method, ready + over + let + f'log.add(""+({expr})); ' + end
    for millis in (0, 100000):
        yield DROP, 'setDragTime(int)', ready + f'drop.setDragTime({millis}); ' + over + 'log.add(drop.getDragTime()+","+drop.isDragValid()); ' + let + end
        yield DROP, 'getDragTime()', scene + f'drop.setDragTime({millis}); return drop.getDragTime();'
    for size in (1, 60):
        yield DROP, 'setTapSquareSize(float)', scene + f'drop.setTapSquareSize({size}); drop.addSource(source); drop.addTarget(target); ' + lift + place + end
    for button in (0, 1, -1):
        yield DROP, 'setButton(int)', scene + f'drop.setButton({button}); drop.addSource(source); drop.addTarget(target); ' + over + place + end
    for x, y in ((0, 0), (14, -10), (-90, 70), (60, -90)):
        for keep in ('true', 'false'):
            yield DROP, 'setKeepWithinStage(boolean)', ready + f'drop.setKeepWithinStage({keep}); drop.setDragActorPosition({x},{y}); ' + over + place + end
        yield DROP, 'setDragActorPosition(float,float)', ready + f'drop.setDragActorPosition({x},{y}); ' + lift + place + end
        yield DROP, 'setTouchOffset(float,float)', ready + f'drop.setTouchOffset({x},{y}); ' + over + place + let + end
    for remove, method in (('drop.removeSource(source);', f'removeSource({SOURCE})'), ('drop.removeTarget(target);', f'removeTarget({TARGET})'), ('drop.clear();', 'clear()')):
        yield DROP, method, ready + remove + over + place + let + end
        yield DROP, method, ready + remove + 'drop.addSource(source); drop.addTarget(target); ' + over + place + let + end
    # The first matching target in order wins, also for nested actors.
    nested = 'var inner=new Actor(); inner.setBounds(10,10,20,20); to.addActor(inner); var second=log.target("n",inner); '
    for order in ('drop.addTarget(target); drop.addTarget(second); ', 'drop.addTarget(second); drop.addTarget(target); '):
        yield DROP, f'addTarget({TARGET})', scene + nested + 'drop.addSource(source); ' + order + over + move('touchDragged', 97, 67, name='v') + let + end
    yield DROP, f'addTarget({TARGET})', ready + 'log.stay=true; ' + over + place + let + place + end
    yield DROP, f'addSource({SOURCE})', ready + 'log.empty=true; ' + over + place + let + place + end
    yield DROP, f'addSource({SOURCE})', ready + lift + move('touchDown', 12, 12, 1, 'v') + move('touchDragged', 50, 50, 1, 'w') + move('touchDragged', 80, 50, name='x') + let + end
    actors = 'log.valid=new Image(drawArt(t,6,4)); log.invalid=new Image(drawArt(t,3,9)); '
    for accept in ('true', 'false'):
        yield DROP, 'getDragActor()', ready + actors + f'log.accept={accept}; ' + lift + place + move('touchDragged', 80, 50, name='r') + place + 'log.add((drop.getDragActor()==log.valid)+","+(drop.getDragActor()==log.invalid)); ' + move('touchDragged', 40, 20, name='v') + place + end
    focus = 'var seen=new DragListener(); from.addListener(seen); '
    for cancel in ('true', 'false'):
        yield DROP, 'setCancelTouchFocus(boolean)', ready + f'drop.setCancelTouchFocus({cancel}); ' + focus + over + 'log.add(""+seen.isDragging()); ' + end
    yield DROP, f'cancelTouchFocusExcept({SOURCE})', ready + 'drop.setCancelTouchFocus(false); ' + focus + over + 'drop.cancelTouchFocusExcept(source); log.add(seen.isDragging()+","+drop.isDragging()); ' + let + end
    yield DROP, f'cancelTouchFocusExcept({SOURCE})', scene + focus + over + 'drop.cancelTouchFocusExcept(source); return seen.isDragging();'
    for owner, name in ((SOURCE, 'Source'), (TARGET, 'Target')):
        yield owner, f'<init>({ACTOR})', scene + f'try {{ new Plain{name}(null); }} catch(Exception e) {{ return e.getMessage(); }} return "accepted";'
        yield owner, 'getActor()', scene + f'return new Plain{name}(from).getActor()==from;'
    yield TARGET, f'<init>({ACTOR})', scene + 'try { new PlainTarget(s.getRoot()); } catch(Exception e) { return e.getMessage(); } return "accepted";'


def edges():
    setup = ('var trace=new AppTrace(); trace.stopAfter=1; trace.run(new EdgeScript(trace,{x},{y},{top},{bottom},{stop})); return trace.log;')
    for y, top, bottom, stop in ((95, 0, 0, 0), (-5, 0, 0, 0), (80, 25, 25, 0), (10, 25, 25, 0), (50, 25, 25, 0), (-5, 0, 0, 1), (-5, 0, 0, 2)):
        for method in (f'drag({EVENT},float,float,int)', 'setPadding(float,float)', f'dragStop({EVENT},float,float,int)', 'setup(float,float,float,float)', f'<init>({UI}ScrollPane)'):
            if method.startswith('dragStop') and stop != 1:
                continue
            yield EDGE, method, setup.format(x=5, y=y, top=top, bottom=bottom, stop=stop)


def fixtures():
    for part in (detectors, actors, drops, edges):
        yield from part()


def type_checks():
    for owner in (DETECTOR, LISTENER, ADAPTER, GESTURE, DROP, SOURCE, TARGET, EDGE):
        yield owner, '@type', f'gesture{owner.replace("$", ".").split(".")[-1]}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'gestureCase{i}()'


def helpers(language):
    java = language == 'java'
    values = {'GestureDetector': 'new GestureDetector(touch)', 'GestureListener': 'touch.plain()', 'GestureAdapter': 'touch.plain()', 'ActorGestureListener': 'new GestureLog()', 'DragAndDrop': 'new DragAndDrop()',
              'Source': 'new PlainSource(new Actor())', 'Target': 'new PlainTarget(new Actor())', 'DragScrollListener': 'new DragScrollListener(new ScrollPane(new Actor()))'}
    for name, value in values.items():
        other = 'new DragAndDrop()' if name != 'DragAndDrop' else 'touch.plain()'
        if java:
            yield f'static Object gesture{name}Type() {{ {BEGIN} Object wide={value}; Object other={other}; var answer=wide instanceof {name} && !(other instanceof {name}); host.end(); return answer; }}\n'
        else:
            yield f'function gesture{name}Type() {{ {ts(BEGIN)} const wide:unknown={value}; const other:unknown={other}; const answer=ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},other); host.end(); return answer; }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object gestureCase{i}() {{ {body} }}\n' if java else f'function gestureCase{i}():any {{ {ts(body).replace("(int)", "").replace("10000000L", "10000000")} }}\n'


JAVA = {
    'GestureTrace': '''import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.backends.headless.mock.input.MockInput;
import com.badlogic.gdx.input.GestureDetector;
import com.badlogic.gdx.math.Vector2;
public class GestureTrace implements GestureDetector.GestureListener {
    public String log = "";
    public boolean accept = true, held;
    private long time = 1;
    public void install() {
        Gdx.input = new MockInput() {
            public long getCurrentEventTime() { return time; }
            public boolean isTouched(int pointer) { return pointer == 1 && held; }
        };
    }
    public void at(int millis) { time = millis * 1000000L + 1; }
    public void add(boolean value) { log += value ? "+" : "-"; }
    static String n(float value) { return "" + Math.round(value * 100); }
    static String p(Vector2 value) { return n(value.x) + "," + n(value.y); }
    private boolean write(String text) { log += text + ";"; return accept; }
    public GestureDetector.GestureAdapter plain() { return new GestureDetector.GestureAdapter(); }
    public boolean touchDown(float x, float y, int pointer, int button) { return write("down " + n(x) + "," + n(y) + "," + pointer + "," + button); }
    public boolean tap(float x, float y, int count, int button) { return write("tap " + n(x) + "," + n(y) + "," + count + "," + button); }
    public boolean longPress(float x, float y) { return write("press " + n(x) + "," + n(y)); }
    public boolean fling(float x, float y, int button) { return write("fling " + Math.round(x) + "," + Math.round(y) + "," + button); }
    public boolean pan(float x, float y, float dx, float dy) { return write("pan " + n(x) + "," + n(y) + "," + n(dx) + "," + n(dy)); }
    public boolean panStop(float x, float y, int pointer, int button) { return write("stop " + n(x) + "," + n(y) + "," + pointer + "," + button); }
    public boolean zoom(float from, float to) { return write("zoom " + n(from) + "," + n(to)); }
    public boolean pinch(Vector2 a, Vector2 b, Vector2 c, Vector2 d) { return write("pinch " + p(a) + "/" + p(b) + "/" + p(c) + "/" + p(d)); }
    public void pinchStop() { write("pinched"); }
}
''',
    'PressScript': '''import com.badlogic.gdx.input.GestureDetector;
public class PressScript implements AppStep {
    private final AppTrace trace; private final GestureTrace touch; private final boolean moved;
    private GestureDetector detector;
    private long start;
    public PressScript(AppTrace trace, GestureTrace touch, boolean moved, boolean accept) { this.trace = trace; this.touch = touch; this.moved = moved; touch.accept = accept; }
    public void at(int frame) {
        if (frame == 0) {
            touch.install();
            detector = new GestureDetector(20, 0.4f, 0.03f, 1, touch);
            detector.touchDown(5f, 6f, 0, 0);
            if (moved) detector.touchDragged(60f, 6f, 0);
            start = System.nanoTime();
        } else if (System.nanoTime() - start > 90000000L) {
            touch.add(detector.touchDragged(7f, 6f, 0));
            touch.add(detector.touchUp(7f, 6f, 0, 0));
            trace.add("done");
        }
    }
}
''',
    'GestureLog': '''import com.badlogic.gdx.math.Vector2;
import com.badlogic.gdx.scenes.scene2d.*;
import com.badlogic.gdx.scenes.scene2d.utils.ActorGestureListener;
public class GestureLog extends ActorGestureListener {
    public String log = "";
    public GestureLog() {}
    public GestureLog(float square, float interval, float press, float delay) { super(square, interval, press, delay); }
    public void add(boolean value) { log += value ? "+" : "-"; }
    static String n(float value) { return "" + Math.round(value * 100); }
    static String p(Vector2 value) { return n(value.x) + "," + n(value.y); }
    static String e(InputEvent event) { return event == null ? "none" : event.getType().toString(); }
    public void touchDown(InputEvent event, float x, float y, int pointer, int button) { log += "down " + e(event) + n(x) + "," + n(y) + "," + pointer + "," + button + ";"; }
    public void touchUp(InputEvent event, float x, float y, int pointer, int button) { log += "up " + e(event) + n(x) + "," + n(y) + "," + pointer + "," + button + ";"; }
    public void tap(InputEvent event, float x, float y, int count, int button) { log += "tap " + e(event) + n(x) + "," + n(y) + "," + count + "," + button + ";"; }
    public void fling(InputEvent event, float x, float y, int button) { log += "fling " + e(event) + Math.round(x) + "," + Math.round(y) + "," + button + ";"; }
    public void pan(InputEvent event, float x, float y, float dx, float dy) { log += "pan " + e(event) + n(x) + "," + n(y) + "," + n(dx) + "," + n(dy) + ";"; }
    public void panStop(InputEvent event, float x, float y, int pointer, int button) { log += "stop " + e(event) + n(x) + "," + n(y) + "," + pointer + "," + button + ";"; }
    public void zoom(InputEvent event, float from, float to) { log += "zoom " + e(event) + n(from) + "," + n(to) + ";"; }
    public void pinch(InputEvent event, Vector2 a, Vector2 b, Vector2 c, Vector2 d) { log += "pinch " + e(event) + p(a) + "/" + p(b) + "/" + p(c) + "/" + p(d) + ";"; }
}
''',
    'PlainSource': '''import com.badlogic.gdx.scenes.scene2d.*;
import com.badlogic.gdx.scenes.scene2d.utils.DragAndDrop;
public class PlainSource extends DragAndDrop.Source {
    public PlainSource(Actor actor) { super(actor); }
    public DragAndDrop.Payload dragStart(InputEvent event, float x, float y, int pointer) {
        var payload = new DragAndDrop.Payload(); payload.setDragActor(new Actor()); return payload;
    }
}
''',
    'PlainTarget': '''import com.badlogic.gdx.scenes.scene2d.*;
import com.badlogic.gdx.scenes.scene2d.utils.DragAndDrop;
public class PlainTarget extends DragAndDrop.Target {
    public PlainTarget(Actor actor) { super(actor); }
    public boolean drag(DragAndDrop.Source source, DragAndDrop.Payload payload, float x, float y, int pointer) { return true; }
    public void drop(DragAndDrop.Source source, DragAndDrop.Payload payload, float x, float y, int pointer) {}
}
''',
    'DropLog': '''import com.badlogic.gdx.scenes.scene2d.*;
import com.badlogic.gdx.scenes.scene2d.utils.DragAndDrop;
public class DropLog {
    public String log = "";
    public boolean accept = true, stay, empty;
    public Actor actor = new Actor(), valid, invalid;
    public DropLog() { actor.setSize(12, 8); }
    public DragAndDrop.Payload payload;
    public void add(String text) { log += text + ";"; }
    public void place(DragAndDrop drop, Stage stage) {
        var at = drop.getDragActor();
        add(at == null ? "none" : Math.round(at.getX()) + "/" + Math.round(at.getY()) + "/" + stage.getActors().size);
    }
    static String n(float value) { return "" + Math.round(value * 10); }
    static String b(boolean value) { return value ? "+" : "-"; }
    public DragAndDrop.Source source(String name, Actor from) {
        return new DragAndDrop.Source(from) {
            public DragAndDrop.Payload dragStart(InputEvent event, float x, float y, int pointer) {
                add(name + " start " + n(x) + "," + n(y) + "," + pointer);
                if (empty) return null;
                if (stay) event.getStage().addActor(actor);
                payload = new DragAndDrop.Payload();
                payload.setObject("cargo"); payload.setDragActor(actor); payload.setValidDragActor(valid); payload.setInvalidDragActor(invalid);
                return payload;
            }
            public void drag(InputEvent event, float x, float y, int pointer) { add(name + " drag " + n(x) + "," + n(y) + "," + pointer); }
            public void dragStop(InputEvent event, float x, float y, int pointer, DragAndDrop.Payload payload, DragAndDrop.Target target) {
                add(name + " stop " + n(x) + "," + n(y) + "," + pointer + b(payload != null) + b(target != null));
            }
        };
    }
    public DragAndDrop.Target target(String name, Actor to) {
        return new DragAndDrop.Target(to) {
            public boolean drag(DragAndDrop.Source source, DragAndDrop.Payload payload, float x, float y, int pointer) { add(name + " over " + n(x) + "," + n(y) + "," + pointer + payload.getObject()); return accept; }
            public void drop(DragAndDrop.Source source, DragAndDrop.Payload payload, float x, float y, int pointer) { add(name + " drop " + n(x) + "," + n(y) + "," + pointer + b(source != null)); }
            public void reset(DragAndDrop.Source source, DragAndDrop.Payload payload) { add(name + " reset" + b(source != null) + b(payload != null)); }
        };
    }
}
''',
    'EdgeScript': '''import com.badlogic.gdx.scenes.scene2d.*;
import com.badlogic.gdx.scenes.scene2d.ui.ScrollPane;
import com.badlogic.gdx.scenes.scene2d.utils.DragScrollListener;
/** Equal speeds make every tick the same size, so only the number of ticks varies. */
public class EdgeScript implements AppStep {
    private final AppTrace trace; private final float x, y, top, bottom; private final int stop;
    private ScrollPane pane; private DragScrollListener listener; private InputEvent event; private long start;
    public EdgeScript(AppTrace trace, float x, float y, float top, float bottom, int stop) { this.trace = trace; this.x = x; this.y = y; this.top = top; this.bottom = bottom; this.stop = stop; }
    public void at(int frame) {
        if (frame == 0) {
            var body = new Actor(); body.setSize(80, 400);
            pane = new ScrollPane(body); pane.setSize(80, 90); pane.validate(); pane.setScrollY(100); pane.updateVisualScroll();
            listener = new DragScrollListener(pane);
            listener.setup(50, 50, 0.01f, 1); listener.setPadding(top, bottom);
            event = new InputEvent(); event.setListenerActor(pane);
            listener.drag(event, x, y, 0);
            if (stop == 1) listener.dragStop(event, x, y, 0);
            if (stop == 2) listener.drag(event, x, 95, 0);
            start = System.nanoTime();
            return;
        }
        float at = pane.getScrollY();
        if (at == 0 || at == pane.getMaxY() || System.nanoTime() - start > 300000000L) {
            listener.dragStop(event, x, y, 0);
            trace.add(Math.round(at) + "/" + Math.round(pane.getMaxY()));
        }
    }
}
''',
}

TS = '''
type Point={x:number;y:number};
const n=(value:number)=>""+Math.round(value*100);
const p=(value:Point)=>n(value.x)+","+n(value.y);
export class GestureTrace {
    log=""; accept=true; held=false; time=1;
    install(){
        const trace=this;
        Gdx.input={...(Gdx.input as any), getCurrentEventTime:()=>trace.time,
            isTouched:(pointer?:number)=>pointer===1 && trace.held} as any;
    }
    at(millis:number){ this.time=millis*1000000+1; }
    add(value:boolean){ this.log+=value?"+":"-"; }
    write(text:string){ this.log+=text+";"; return this.accept; }
    plain(){ return new GestureAdapter(); }
    touchDown(x:number,y:number,pointer:number,button:number){ return this.write("down "+n(x)+","+n(y)+","+pointer+","+button); }
    tap(x:number,y:number,count:number,button:number){ return this.write("tap "+n(x)+","+n(y)+","+count+","+button); }
    longPress(x:number,y:number){ return this.write("press "+n(x)+","+n(y)); }
    fling(x:number,y:number,button:number){ return this.write("fling "+Math.round(x)+","+Math.round(y)+","+button); }
    pan(x:number,y:number,dx:number,dy:number){ return this.write("pan "+n(x)+","+n(y)+","+n(dx)+","+n(dy)); }
    panStop(x:number,y:number,pointer:number,button:number){ return this.write("stop "+n(x)+","+n(y)+","+pointer+","+button); }
    zoom(from:number,to:number){ return this.write("zoom "+n(from)+","+n(to)); }
    pinch(a:Point,b:Point,c:Point,d:Point){ return this.write("pinch "+p(a)+"/"+p(b)+"/"+p(c)+"/"+p(d)); }
    pinchStop(){ this.write("pinched"); }
}
export class PressScript {
    detector:any=null; start=0;
    constructor(public trace:AppTrace, public touch:GestureTrace, public moved:boolean, accept:boolean){ touch.accept=accept; }
    at(frame:number){
        const touch=this.touch;
        if(frame===0){
            touch.install();
            this.detector=new GestureDetector(20,0.4,0.03,1,touch);
            this.detector.touchDown(5,6,0,0);
            if(this.moved) this.detector.touchDragged(60,6,0);
            this.start=Date.now();
        } else if(Date.now()-this.start>90){
            touch.add(this.detector.touchDragged(7,6,0));
            touch.add(this.detector.touchUp(7,6,0,0));
            this.trace.add("done");
        }
    }
}
export interface GestureLog extends ActorGestureListener {log:string;add(value:boolean):void}
const e=(event:any)=>event==null?"none":event.getType().toString();
function gestures(...args:number[]):GestureLog {
    const g=(args.length ? new ActorGestureListener(args[0],args[1],args[2],args[3]) : new ActorGestureListener()) as GestureLog;
    g.log="";
    g.add=(value:boolean)=>{ g.log+=value?"+":"-"; };
    g.touchDown=(event:any,x:number,y:number,pointer:number,button:number)=>{ g.log+="down "+e(event)+n(x)+","+n(y)+","+pointer+","+button+";"; };
    g.touchUp=(event:any,x:number,y:number,pointer:number,button:number)=>{ g.log+="up "+e(event)+n(x)+","+n(y)+","+pointer+","+button+";"; };
    g.tap=(event:any,x:number,y:number,count:number,button:number)=>{ g.log+="tap "+e(event)+n(x)+","+n(y)+","+count+","+button+";"; };
    g.fling=(event:any,x:number,y:number,button:number)=>{ g.log+="fling "+e(event)+Math.round(x)+","+Math.round(y)+","+button+";"; };
    g.pan=(event:any,x:number,y:number,dx:number,dy:number)=>{ g.log+="pan "+e(event)+n(x)+","+n(y)+","+n(dx)+","+n(dy)+";"; };
    g.panStop=(event:any,x:number,y:number,pointer:number,button:number)=>{ g.log+="stop "+e(event)+n(x)+","+n(y)+","+pointer+","+button+";"; };
    g.zoom=(event:any,from:number,to:number)=>{ g.log+="zoom "+e(event)+n(from)+","+n(to)+";"; };
    g.pinch=(event:any,a:Point,b:Point,c:Point,d:Point)=>{ g.log+="pinch "+e(event)+p(a)+"/"+p(b)+"/"+p(c)+"/"+p(d)+";"; };
    return g;
}
export const GestureLog:{new(square?:number,interval?:number,press?:number,delay?:number):GestureLog}=gestures as any;
function plainSource(actor:Actor|null):Source {
    const source=new Source(actor);
    source.dragStart=()=>{ const payload=new Payload(); payload.setDragActor(new Actor()); return payload; };
    return source;
}
export const PlainSource:{new(actor:Actor|null):Source}=plainSource as any;
export type PlainSource=Source;
function plainTarget(actor:Actor|null):Target {
    const target=new Target(actor);
    target.drag=()=>true;
    target.drop=()=>{};
    return target;
}
export const PlainTarget:{new(actor:Actor|null):Target}=plainTarget as any;
export type PlainTarget=Target;
const t10=(value:number)=>""+Math.round(value*10);
const sign=(value:boolean)=>value?"+":"-";
export class DropLog {
    log=""; accept=true; stay=false; empty=false;
    actor:Actor=new Actor(); valid:Actor|null=null; invalid:Actor|null=null;
    constructor(){ this.actor.setSize(12,8); }
    payload:Payload|null=null;
    add(text:string){ this.log+=text+";"; }
    place(drop:any,stage:any){
        const at=drop.getDragActor();
        this.add(at==null ? "none" : Math.round(at.getX())+"/"+Math.round(at.getY())+"/"+stage.getActors().size);
    }
    source(name:string,from:Actor):Source {
        const log=this, source=new Source(from);
        source.dragStart=(event:any,x:number,y:number,pointer:number)=>{
            log.add(name+" start "+t10(x)+","+t10(y)+","+pointer);
            if(log.empty) return null;
            if(log.stay) event.getStage().addActor(log.actor);
            const payload=new Payload();
            log.payload=payload;
            payload.setObject("cargo"); payload.setDragActor(log.actor); payload.setValidDragActor(log.valid); payload.setInvalidDragActor(log.invalid);
            return payload;
        };
        source.drag=(event:any,x:number,y:number,pointer:number)=>{ log.add(name+" drag "+t10(x)+","+t10(y)+","+pointer); };
        source.dragStop=(event:any,x:number,y:number,pointer:number,payload:any,target:any)=>{ log.add(name+" stop "+t10(x)+","+t10(y)+","+pointer+sign(payload!=null)+sign(target!=null)); };
        return source;
    }
    target(name:string,to:Actor):Target {
        const log=this, target=new Target(to);
        target.drag=(source:any,payload:any,x:number,y:number,pointer:number)=>{ log.add(name+" over "+t10(x)+","+t10(y)+","+pointer+payload.getObject()); return log.accept; };
        target.drop=(source:any,payload:any,x:number,y:number,pointer:number)=>{ log.add(name+" drop "+t10(x)+","+t10(y)+","+pointer+sign(source!=null)); };
        target.reset=(source:any,payload:any)=>{ log.add(name+" reset"+sign(source!=null)+sign(payload!=null)); };
        return target;
    }
}
export class EdgeScript {
    pane:any=null; listener:any=null; event:any=null; start=0;
    constructor(public trace:AppTrace, public x:number, public y:number, public top:number, public bottom:number, public stop:number){}
    at(frame:number){
        if(frame===0){
            const body=new Actor(); body.setSize(80,400);
            const pane=new ScrollPane(body); pane.setSize(80,90); pane.validate(); pane.setScrollY(100); pane.updateVisualScroll();
            const listener=new DragScrollListener(pane);
            listener.setup(50,50,0.01,1); listener.setPadding(this.top,this.bottom);
            const event=new InputEvent(); event.setListenerActor(pane);
            listener.drag(event,this.x,this.y,0);
            if(this.stop===1) listener.dragStop(event,this.x,this.y,0);
            if(this.stop===2) listener.drag(event,this.x,95,0);
            this.pane=pane; this.listener=listener; this.event=event; this.start=Date.now();
            return;
        }
        const at=this.pane.getScrollY();
        if(at===0 || at===this.pane.getMaxY() || Date.now()-this.start>300){
            this.listener.dragStop(this.event,this.x,this.y,0);
            this.trace.add(Math.round(at)+"/"+Math.round(this.pane.getMaxY()));
        }
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    for name, source in JAVA.items():
        (directory/f'fixture/{name}.java').write_text('package probes;\n' + source)
    (directory/'gestures.ts').write_text(f'import {{Gdx, GestureAdapter, GestureDetector}} from "{ROOT}/modules/gdx/game.c";\n'
                                         f'import {{Actor, ActorGestureListener, DragScrollListener, InputEvent, Payload, ScrollPane, Source, Target}} from "{ROOT}/modules/gdx/scene.c";\n'
                                         'import {AppTrace} from "./app-trace.ts";\n' + TS)
    names = list(JAVA)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.writelines(f'probes.{name} gestures.ts\n' for name in names)
    java = ''.join(f'import probes.{name};\n' for name in names) + ''.join(f'import {owner.replace("$", ".")};\n' for owner, _ in IMPORTS)
    return java, f'import {{{", ".join(names)}}} from "./gestures.ts";\n'
