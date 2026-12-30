"""Animation controllers of models and controllers of cameras."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
P = 'com.badlogic.gdx.graphics.g3d.utils.'
AC, BASE, CAMERA, WALK = (P + n for n in ('AnimationController', 'BaseAnimationController', 'CameraInputController', 'FirstPersonCameraController'))
DESC, LISTENER, POSE = AC + '$AnimationDesc', AC + '$AnimationListener', BASE + '$Transform'
S, L, D = 'java.lang.String', LISTENER, DESC
V3, Q, M4 = 'com.badlogic.gdx.math.Vector3', 'com.badlogic.gdx.math.Quaternion', 'com.badlogic.gdx.math.Matrix4'
FORMS = {
    'setAnimation': [f'{S}', f'{S},int', f'{S},{L}', f'{S},int,{L}', f'{S},int,float,{L}', f'{S},float,float,int,float,{L}'],
    'animate': [f'{S},float', f'{S},{L},float', f'{S},int,{L},float', f'{S},int,float,{L},float', f'{S},float,float,int,float,{L},float'],
    'queue': [f'{S},int,float,{L},float', f'{S},float,float,int,float,{L},float'],
    'action': [f'{S},int,float,{L},float', f'{S},float,float,int,float,{L},float'],
}
STATE = ('current', 'queued', 'previous', 'inAction', 'queuedTransitionTime', 'transitionCurrentTime', 'transitionTargetTime')
FIELDS = ('animation', 'speed', 'time', 'offset', 'duration', 'loopCount', 'listener')


def walks():
    """Scripts: a letter and a form for a call, or a time to let pass."""
    for form in range(6):
        for times in ('0,0.3,0.9,1.2,0.5', '1,1,0.5', '2.5,0.1', '-0.4,0.2'):
            for clip in ('walk', 'turn'):
                yield 'setAnimation', form, f's{form}:{clip},' + times
        yield 'setAnimation', form, f's{form}:walk,0.4,s{form}:walk,0.2,s0:turn,0.3'
        yield 'setAnimation', form, f's{form}:walk,0.4,a{form % 5}:turn,0.1,s{form}:still,0.3'
        yield 'setAnimation', form, f's{form}:gone'
        yield 'setAnimation', form, f's0:walk,0.2,s{form}:none,0.2'
    for form in range(5):
        for clip in ('walk', 'turn', 'grow', 'still', 'gone'):
            yield 'animate', form, f's2:walk,0.3,a{form}:{clip},0.1,0.2,0.4,0.9'
        yield 'animate', form, f'a{form}:walk,0.3,a{form}:turn,0.1,a{form}:grow,0.1,1'
        yield 'animate', form, f's1:walk,0.3,same,a{form}:walk,0.1,0.3,1'
        yield 'animate', form, f's1:walk,0.3,k0:turn,0.1,a{form}:grow,0.5,1.4,0.3'
    for letter, name in (('q', 'queue'), ('k', 'action')):
        for form in range(2):
            for clip in ('walk', 'turn', 'grow', 'gone'):
                yield name, form, f's1:walk,0.3,{letter}{form}:{clip},0.1,0.2,0.9,0.4,1.1,3'
            yield name, form, f'{letter}{form}:turn,0.5,0.7,2'
            yield name, form, f's0:walk,0.4,q0:grow,{letter}{form}:turn,0.5,0.3,1.7,2'
            yield name, form, f's3:walk,0.4,k0:grow,0.1,{letter}{form}:turn,0.5,2,0.3,2'
            yield name, form, f's1:walk,2,q1:turn,{letter}{form}:walk,6'
    yield 'action', 0, 's1:walk,0.2,forever'


def views():
    """Input for a camera: names of calls with their numbers."""
    drags = ('down 10 20 0 0', 'drag 60 50 0', 'drag 90 45 0', 'up 90 45 0 0', 'drag 10 10 0')
    for button in range(4):
        yield 'touchDragged(int,int,int)', ';'.join(drags).replace(' 0 0', f' 0 {button}')
        yield 'touchDown(int,int,int,int)', f'down 1 2 0 {button};down 5 6 1 0;drag 30 30 0'
        yield 'touchUp(int,int,int,int)', f'down 1 2 0 {button};up 1 2 0 0;drag 30 30 0;up 1 2 0 {button}'
        yield 'setInvertedControls(boolean)', f'invert 1;down 10 20 0 {button};drag 60 50 0;invert 1;invert 0;drag 80 20 0'
        yield 'touchDragged(int,int,int)', f'fixed;down 10 20 0 {button};drag 60 50 0'
    pinch = 'down 10 20 0 0;down 100 20 1 0;drag 140 30 1;drag 180 40 1;drag 60 20 1;up 60 20 1 0;drag 90 90 0;up 90 90 0 0'
    yield 'touchDragged(int,int,int)', pinch
    yield 'touchDragged(int,int,int)', 'follow;' + pinch
    for x, y in ((0, 1), (3, -2), (0, 0)):
        yield 'scrolled(float,float)', f'scroll {x} {y}'
        yield 'scrolled(float,float)', f'follow;scroll {x} {y};scroll {x} {y}'
        yield 'zoom(float)', f'zoom {y};zoom 0.5'
        yield 'zoom(float)', f'key 62;zoom {y};press 62;zoom 0.5;release 62;zoom 2'
    for key in (51, 47, 29, 32, 45):
        yield 'keyDown(int)', f'press {key};update'
        yield 'keyUp(int)', f'press {key};press 51;release {key};update'
        yield 'update()', f'press {key};press 29;update;update'
        yield 'update()', f'fixed;press {key};update'
    yield 'update()', 'update;press 51;press 47;update'
    yield 'keyDown(int)', 'key 62;down 5 5 0 0;drag 50 50 0;press 62;down 5 5 0 0;drag 50 50 0;release 62;drag 90 90 0'


def steps():
    for key in (51, 47, 29, 32, 45, 33, 60):
        yield 'keyDown(int)', f'press {key};move 0.5'
        yield 'keyUp(int)', f'press {key};press 45;release {key};move 0.5;release {key}'
        yield 'update(float)', f'press {key};move 0.5;move -1;move 0'
        yield 'update()', f'press {key};press 29;update;update'
        yield 'setVelocity(float)', f'velocity 2.5;press {key};move 0.5'
        yield 'autoUpdate', f'fixed;press {key};move 0.5'
    for x, y in ((0, 0), (10, 0), (0, -7), (13, 21)):
        yield 'touchDragged(int,int,int)', f'moved {x} {y};drag 5 6 0;drag 1 1 0;move 0'
        yield 'setDegreesPerPixel(float)', f'degrees 2;moved {x} {y};drag 5 6 0;press 51;move 1'


def type_checks():
    for owner, name in ((AC, 'ANIMATION'), (BASE, 'BASE'), (CAMERA, 'CAMERA'), (WALK, 'WALK'), (DESC, 'DESC'), (POSE, 'POSE'), (LISTENER, 'LISTENER')):
        yield owner, '@type', f'ControllerProbe.identity("{name.lower()}")'


def cases():
    yield from type_checks()
    model = 'com.badlogic.gdx.graphics.g3d.ModelInstance'
    yield AC, f'<init>({model})', 'ControllerProbe.fresh(0)'
    yield BASE, f'<init>({model})', 'ControllerProbe.fresh(1)'
    yield BASE, 'target', 'ControllerProbe.fresh(1)'
    camera = 'com.badlogic.gdx.graphics.Camera'
    yield CAMERA, f'<init>({camera})', 'ControllerProbe.look("fields")'
    yield WALK, f'<init>({camera})', 'ControllerProbe.walk("fields")'
    for field in ('activateKey', 'alwaysScroll', 'autoUpdate', 'backwardKey', 'camera', 'forwardButton', 'forwardKey', 'forwardTarget', 'pinchZoomFactor', 'rotateAngle', 'rotateButton',
                  'rotateLeftKey', 'rotateRightKey', 'scrollFactor', 'scrollTarget', 'target', 'translateButton', 'translateTarget', 'translateUnits'):
        yield CAMERA, field, 'ControllerProbe.look("fields")'
        yield CAMERA, field, 'ControllerProbe.look("change;fields;press 7;press 8;press 9;press 10;update;down 1 1 0 3;drag 40 40 0;up 1 1 0 3;down 1 1 0 4;drag 40 40 0;scroll 1 1")'
    for field in ('autoUpdate', 'backwardKey', 'downKey', 'forwardKey', 'strafeLeftKey', 'strafeRightKey', 'upKey'):
        yield WALK, field, 'ControllerProbe.walk("fields")'
        yield WALK, field, 'ControllerProbe.walk("change;fields;press 7;press 9;press 11;move 1")'
    for method, script in views():
        yield CAMERA, method, f'ControllerProbe.look("{script}")'
    for method, script in steps():
        yield WALK, method, f'ControllerProbe.walk("{script}")'
    seen = 0
    for method, form, script in walks():
        yield AC, f'{method}({FORMS[method][form]})', f'ControllerProbe.play("{script}")'
        yield AC, 'update(float)', f'ControllerProbe.play("{script},0.1,pause,5")'
        yield AC, STATE[seen % len(STATE)], f'ControllerProbe.play("{script}")'
        yield DESC, FIELDS[seen % len(FIELDS)], f'ControllerProbe.play("{script}")'
        yield LISTENER, ('onEnd', 'onLoop')[seen % 2] + f'({DESC})', f'ControllerProbe.play("{script},9")'
        seen += 1
    for clip in ('walk', 'turn', 'grow', 'still'):
        for field in ('paused', 'allowSameAnimation'):
            yield AC, field, f'ControllerProbe.play("s1:{clip},0.2,{"pause" if field == "paused" else "same"},0.3,s1:{clip},0.4,a1:{clip},0.1,0.5")'
    for number in range(5):
        for method in ('<init>()', 'idt()', 'reset()', f'set({POSE})', f'set({V3},{Q},{V3})', f'lerp({POSE},float)', f'lerp({V3},{Q},{V3},float)',
                       f'toMatrix4({M4})', 'toString()'):
            name = method.split('(')[0].strip('<>') + ('Parts' if ',com' in method else '')
            yield POSE, method, f'ControllerProbe.pose("{name}",{number})'
        for field in ('translation', 'rotation', 'scale'):
            yield POSE, field, f'ControllerProbe.pose("{field}",{number})'


def helpers(language):
    return ()


JAVA = r'''package probes;
import com.badlogic.gdx.*;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g3d.*;
import com.badlogic.gdx.graphics.g3d.model.*;
import com.badlogic.gdx.graphics.g3d.model.Animation;
import com.badlogic.gdx.graphics.g3d.utils.*;
import com.badlogic.gdx.graphics.g3d.utils.AnimationController.*;
import com.badlogic.gdx.graphics.g3d.utils.BaseAnimationController.Transform;
import com.badlogic.gdx.input.GestureDetector;
import com.badlogic.gdx.math.*;
import com.badlogic.gdx.backends.headless.mock.input.MockInput;
import com.badlogic.gdx.backends.headless.mock.graphics.MockGraphics;
import com.badlogic.gdx.utils.Array;
import com.badlogic.gdx.utils.reflect.ClassReflection;
public class ControllerProbe {
    static String n(double value) { return "" + Math.round(value * 1000); }
    static String v(Vector3 value) { return n(value.x) + "," + n(value.y) + "," + n(value.z); }
    static String m(Matrix4 value) { String out = ""; for (float part : value.val) out += n(part) + ","; return out; }
    static NodeAnimation track(Node node, float[][] moves, float[][] turns, float[][] sizes) {
        NodeAnimation track = new NodeAnimation();
        track.node = node;
        if (moves != null) { track.translation = new Array<>(); for (float[] k : moves) track.translation.add(new NodeKeyframe<>(k[0], new Vector3(k[1], k[2], k[3]))); }
        if (turns != null) { track.rotation = new Array<>(); for (float[] k : turns) track.rotation.add(new NodeKeyframe<>(k[0], new Quaternion(k[1], k[2], k[3], k[4]).nor())); }
        if (sizes != null) { track.scaling = new Array<>(); for (float[] k : sizes) track.scaling.add(new NodeKeyframe<>(k[0], new Vector3(k[1], k[2], k[3]))); }
        return track;
    }
    static ModelInstance model() {
        Model model = new Model();
        Node a = new Node(), b = new Node();
        a.id = "a"; b.id = "b"; a.translation.set(1, 2, 3); b.scale.set(2, 2, 2); b.translation.set(0, 5, 0);
        a.addChild(b); model.nodes.add(a);
        Animation walk = new Animation(), turn = new Animation(), grow = new Animation(), still = new Animation();
        walk.id = "walk"; walk.duration = 1; turn.id = "turn"; turn.duration = 2; grow.id = "grow"; grow.duration = 0.75f; still.id = "still";
        walk.nodeAnimations.add(track(a, new float[][] {{0, 0, 0, 0}, {0.25f, 1, 0, 0}, {0.5f, 1, 4, 0}, {1, 0, 4, 8}}, null, new float[][] {{0, 2, 1, 1}}));
        turn.nodeAnimations.add(track(b, null, new float[][] {{0.5f, 0, 0, 0, 1}, {1, 0, 1, 0, 1}, {2, 1, 0, 0, 0}}, null));
        turn.nodeAnimations.add(track(a, new float[][] {{0, 9, 9, 9}}, null, null));
        grow.nodeAnimations.add(track(b, null, null, new float[][] {{0, 1, 1, 1}, {0.75f, 3, 4, 5}}));
        still.nodeAnimations.add(track(a, null, new float[][] {{0, 0, 0, 1, 1}}, null));
        model.animations.add(walk); model.animations.add(turn); model.animations.add(grow); model.animations.add(still);
        model.calculateTransforms();
        return new ModelInstance(model);
    }
    static String d(AnimationDesc desc) {
        return desc == null ? "-" : (desc.animation == null ? "none" : desc.animation.id) + "/" + n(desc.time) + "/" + n(desc.speed) + "/" + n(desc.offset) + "/" + n(desc.duration) + "/" + desc.loopCount + (desc.listener == null ? "" : "L");
    }
    static String log;
    public static String play(String script) {
        log = "";
        ModelInstance model = model();
        AnimationController c = new AnimationController(model);
        AnimationListener l = new AnimationListener() {
            public void onEnd(AnimationDesc desc) { log += "end " + d(desc) + ";"; }
            public void onLoop(AnimationDesc desc) { log += "loop " + d(desc) + ";"; }
        };
        try {
            for (String step : script.split(",")) {
                char kind = step.charAt(0);
                if (step.equals("pause")) c.paused = !c.paused;
                else if (step.equals("same")) c.allowSameAnimation = true;
                else if (step.equals("forever")) c.action("turn", -1, 1, l, 0.2f);
                else if (kind >= 'a') {
                    String id = step.substring(3);
                    if (id.equals("none")) id = null;
                    int form = step.charAt(1) - '0';
                    AnimationDesc got = null;
                    if (kind == 's') got = form == 0 ? c.setAnimation(id) : form == 1 ? c.setAnimation(id, -1) : form == 2 ? c.setAnimation(id, l) : form == 3 ? c.setAnimation(id, 2, l) : form == 4 ? c.setAnimation(id, 3, -1.5f, l) : c.setAnimation(id, 0.25f, 0.5f, 2, 0.5f, l);
                    if (kind == 'a') got = form == 0 ? c.animate(id, 0.25f) : form == 1 ? c.animate(id, l, 0.25f) : form == 2 ? c.animate(id, 2, l, 0) : form == 3 ? c.animate(id, -1, -2, l, 0.5f) : c.animate(id, 0.125f, -1, 2, 1, l, 0.25f);
                    if (kind == 'q') got = form == 0 ? c.queue(id, 1, 2, l, 0.25f) : c.queue(id, 0.125f, 0.5f, 2, 1, null, 0.5f);
                    if (kind == 'k') got = form == 0 ? c.action(id, 1, 2, l, 0.25f) : c.action(id, 0.125f, 0.5f, 2, 1, l, 0.5f);
                    log += d(got) + ";";
                } else c.update(Float.parseFloat(step));
                log += d(c.current) + " " + d(c.queued) + " " + d(c.previous) + " " + c.inAction + n(c.queuedTransitionTime) + "," + n(c.transitionCurrentTime) + "," + n(c.transitionTargetTime) + ";";
                Node a = model.nodes.first();
                log += a.isAnimated + m(a.localTransform) + a.getChild(0).isAnimated + m(a.getChild(0).globalTransform) + ";";
            }
        } catch (Exception e) { log += "!" + e.getClass().getSimpleName() + (e instanceof NullPointerException ? "" : e.getMessage()); }
        return log;
    }
    public static String fresh(int base) {
        ModelInstance model = model();
        if (base == 1) return "" + (new BaseAnimationController(model).target == model);
        AnimationController c = new AnimationController(model);
        return "" + (c.target == model) + d(c.current) + d(c.queued) + d(c.previous) + c.paused + c.inAction + c.allowSameAnimation + c.transitionTargetTime;
    }
    static Input input; static Graphics graphics; static int movedX, movedY; static float delta;
    static AppTrace host;
    static void begin() {
        host = new AppTrace(); host.begin();
        input = Gdx.input; graphics = Gdx.graphics; movedX = movedY = 0;
        Gdx.input = new MockInput() { public int getDeltaX() { return movedX; } public int getDeltaY() { return movedY; } public long getCurrentEventTime() { return 1; } };
        Gdx.graphics = new MockGraphics() { public int getWidth() { return 200; } public int getHeight() { return 100; } public float getDeltaTime() { return 0.25f; } };
    }
    static void end() { Gdx.input = input; Gdx.graphics = graphics; host.end(); }
    static PerspectiveCamera camera() {
        PerspectiveCamera camera = new PerspectiveCamera(60, 200, 100);
        camera.position.set(1, 2, 10); camera.lookAt(0, 0.5f, 0); camera.near = 1; camera.far = 50; camera.update();
        return camera;
    }
    static String c(Camera camera) { return v(camera.position) + "/" + v(camera.direction) + "/" + v(camera.up) + "/" + m(camera.view); }
    static int[] ints(String[] step) { int[] out = new int[step.length]; for (int i = 1; i < step.length; i++) out[i] = (int)Float.parseFloat(step[i]); return out; }
    public static String look(String script) {
        begin();
        String out = "";
        try {
            PerspectiveCamera camera = camera();
            CameraInputController it = new CameraInputController(camera);
            for (String line : script.split(";")) {
                String[] step = line.split(" ");
                int[] at = ints(step);
                switch (step[0]) {
                case "fields": out += it.activateKey + "," + it.alwaysScroll + it.autoUpdate + it.backwardKey + (it.camera == camera) + it.forwardButton + "," + it.forwardKey + it.forwardTarget + n(it.pinchZoomFactor) + "," + n(it.rotateAngle) + "," + it.rotateButton + "," + it.rotateLeftKey + "," + it.rotateRightKey + "," + n(it.scrollFactor) + it.scrollTarget + v(it.target) + it.translateButton + it.translateTarget + n(it.translateUnits); break;
                case "change": it.forwardKey = 7; it.backwardKey = 8; it.rotateLeftKey = 9; it.rotateRightKey = 10; it.rotateButton = 3; it.translateButton = 4; it.forwardButton = 5; it.scrollFactor = 0.3f; it.scrollTarget = true; it.translateUnits = 3; it.rotateAngle = 90; it.translateTarget = false; it.forwardTarget = false; it.target.set(1, 1, 1); it.pinchZoomFactor = 2; break;
                case "fixed": it.autoUpdate = false; break;
                case "follow": it.scrollTarget = true; break;
                case "key": it.activateKey = at[1]; it.alwaysScroll = false; break;
                case "invert": it.setInvertedControls(at[1] == 1); break;
                case "down": out += it.touchDown(at[1], at[2], at[3], at[4]); break;
                case "drag": out += it.touchDragged(at[1], at[2], at[3]); break;
                case "up": out += it.touchUp(at[1], at[2], at[3], at[4]); break;
                case "scroll": out += it.scrolled(at[1], at[2]); break;
                case "zoom": out += it.zoom(Float.parseFloat(step[1])); break;
                case "press": out += it.keyDown(at[1]); break;
                case "release": out += it.keyUp(at[1]); break;
                case "update": it.update(); break;
                }
                out += c(camera) + v(it.target) + ";";
            }
        } catch (Exception e) { out += "!" + e.getClass().getSimpleName(); }
        end();
        return out;
    }
    public static String walk(String script) {
        begin();
        String out = "";
        try {
            PerspectiveCamera camera = camera();
            FirstPersonCameraController it = new FirstPersonCameraController(camera);
            for (String line : script.split(";")) {
                String[] step = line.split(" ");
                int[] at = ints(step);
                switch (step[0]) {
                case "fields": out += it.autoUpdate + "" + it.backwardKey + "," + it.downKey + "," + it.forwardKey + "," + it.strafeLeftKey + "," + it.strafeRightKey + "," + it.upKey; break;
                case "change": it.backwardKey = 8; it.downKey = 11; it.forwardKey = 7; it.strafeLeftKey = 9; it.strafeRightKey = 10; it.upKey = 12; it.autoUpdate = false; break;
                case "fixed": it.autoUpdate = false; break;
                case "velocity": it.setVelocity(Float.parseFloat(step[1])); break;
                case "degrees": it.setDegreesPerPixel(at[1]); break;
                case "moved": movedX = at[1]; movedY = at[2]; break;
                case "drag": out += it.touchDragged(at[1], at[2], at[3]); break;
                case "press": out += it.keyDown(at[1]); break;
                case "release": out += it.keyUp(at[1]); break;
                case "update": it.update(); break;
                case "move": it.update(Float.parseFloat(step[1])); break;
                }
                out += c(camera) + ";";
            }
        } catch (Exception e) { out += "!" + e.getClass().getSimpleName(); }
        end();
        return out;
    }
    static String t(Transform value) { return v(value.translation) + "/" + n(value.rotation.x) + "," + n(value.rotation.y) + "," + n(value.rotation.z) + "," + n(value.rotation.w) + "/" + v(value.scale); }
    static Transform made(int number) {
        Transform out = new Transform();
        if (number > 0) out.set(new Vector3(number, 2, -3), new Quaternion(0, number, 1, 1).nor(), new Vector3(1, number, 0.5f));
        return out;
    }
    public static String pose(String action, int number) {
        Transform a = made(number), b = made(3);
        Transform got = null;
        switch (action) {
        case "init": return t(new Transform());
        case "idt": got = a.idt(); break;
        case "reset": a.reset(); break;
        case "set": got = a.set(b); break;
        case "setParts": got = a.set(b.translation, b.rotation, b.scale); break;
        case "lerp": got = a.lerp(b, number / 4f); break;
        case "lerpParts": got = a.lerp(b.translation, b.rotation, b.scale, number / 4f); break;
        case "toMatrix4": Matrix4 out = new Matrix4(); return (a.toMatrix4(out) == out) + m(out);
        case "toString": return new Transform().toString();
        case "translation": a.translation.x += 5; break;
        case "rotation": a.rotation.idt(); break;
        case "scale": a.scale.scl(2); break;
        }
        return t(a) + (got == a);
    }
    public static String identity(String name) {
        PerspectiveCamera camera = camera();
        AnimationController controller = new AnimationController(model());
        controller.setAnimation("walk");
        Object[] made = {controller, new BaseAnimationController(model()), new CameraInputController(camera), new FirstPersonCameraController(camera), controller.current, new Transform()};
        Class[] types = {AnimationController.class, BaseAnimationController.class, CameraInputController.class, FirstPersonCameraController.class, AnimationDesc.class, Transform.class, AnimationListener.class};
        String[] names = {"animation", "base", "camera", "walk", "desc", "pose", "listener"};
        String out = "";
        for (int i = 0; i < names.length; i++) {
            if (!names[i].equals(name)) continue;
            out += ClassReflection.getSimpleName(types[i]) + ClassReflection.isMemberClass(types[i]) + ClassReflection.isStaticClass(types[i]);
            for (Object value : made) out += ClassReflection.isInstance(types[i], value);
        }
        return out;
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/ControllerProbe.java').write_text(JAVA)
    gdx = f'{ROOT}/modules/gdx'
    (directory/'controllerprobe.ts').write_text(f'''import {{Animation, Model, ModelInstance, Node, NodeAnimation, NodeKeyframe}} from "{gdx}/records.c";
import {{Array as GdxArray}} from "{gdx}/collections.c";
import {{PerspectiveCamera, Vector3}} from "{gdx}/vector3.c";
import {{Matrix4, Quaternion}} from "{gdx}/math.c";
import {{ClassReflection}} from "{gdx}/contracts.c";
import {{Gdx}} from "{gdx}/game.c";
import {{AppTrace}} from "./app-trace.ts";
import {{AnimationController, BaseAnimationController, CameraInputController, FirstPersonCameraController}} from "{gdx}/controllers.c";
''' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ControllerProbe controllerprobe.ts\n')
    return 'import probes.ControllerProbe;\n', 'import {ControllerProbe} from "./controllerprobe.ts";\n'


TS = r'''
const Transform=BaseAnimationController.Transform;
const n=(value:number)=>""+(Math.round(value*1000)+0);
const v=(value:any)=>n(value.x)+","+n(value.y)+","+n(value.z);
const m=(value:any)=>{ let out=""; for(let i=0;i<16;i++) out+=n(value.val[i])+","; return out; };
type Keys=number[][]|null;
function track(node:any,moves:Keys,turns:Keys,sizes:Keys):any {
    const out:any=new NodeAnimation();
    out.node=node;
    if(moves) { out.translation=new GdxArray(); for(const k of moves) out.translation.add(new NodeKeyframe(k[0],new Vector3(k[1],k[2],k[3]))); }
    if(turns) { out.rotation=new GdxArray(); for(const k of turns) out.rotation.add(new NodeKeyframe(k[0],new Quaternion(k[1],k[2],k[3],k[4]).nor())); }
    if(sizes) { out.scaling=new GdxArray(); for(const k of sizes) out.scaling.add(new NodeKeyframe(k[0],new Vector3(k[1],k[2],k[3]))); }
    return out;
}
function model():any {
    const model:any=new Model(), a:any=new Node(), b:any=new Node();
    a.id="a"; b.id="b"; a.translation.set(1,2,3); b.scale.set(2,2,2); b.translation.set(0,5,0);
    a.addChild(b); model.nodes.add(a);
    const walk:any=new Animation(), turn:any=new Animation(), grow:any=new Animation(), still:any=new Animation();
    walk.id="walk"; walk.duration=1; turn.id="turn"; turn.duration=2; grow.id="grow"; grow.duration=0.75; still.id="still";
    walk.nodeAnimations.add(track(a,[[0,0,0,0],[0.25,1,0,0],[0.5,1,4,0],[1,0,4,8]],null,[[0,2,1,1]]));
    turn.nodeAnimations.add(track(b,null,[[0.5,0,0,0,1],[1,0,1,0,1],[2,1,0,0,0]],null));
    turn.nodeAnimations.add(track(a,[[0,9,9,9]],null,null));
    grow.nodeAnimations.add(track(b,null,null,[[0,1,1,1],[0.75,3,4,5]]));
    still.nodeAnimations.add(track(a,null,[[0,0,0,1,1]],null));
    model.animations.add(walk); model.animations.add(turn); model.animations.add(grow); model.animations.add(still);
    model.calculateTransforms();
    return new ModelInstance(model);
}
const d=(desc:any)=>desc===null ? "-" : (desc.animation===null ? "none" : desc.animation.id)+"/"+n(desc.time)+"/"+n(desc.speed)+"/"+n(desc.offset)+"/"+n(desc.duration)+"/"+desc.loopCount+(desc.listener===null ? "" : "L");
let input:any, graphics:any, host:AppTrace, movedX=0, movedY=0;
function begin() {
    host=new AppTrace(); host.begin(); input=Gdx.input; graphics=Gdx.graphics; movedX=0; movedY=0;
    Gdx.input={getDeltaX:()=>movedX,getDeltaY:()=>movedY,getCurrentEventTime:()=>1,isTouched:()=>false} as any;
    Gdx.graphics={getWidth:()=>200,getHeight:()=>100,getDeltaTime:()=>0.25} as any;
}
function end() { Gdx.input=input; Gdx.graphics=graphics; host.end(); }
function camera():any {
    const camera:any=new PerspectiveCamera(60,200,100);
    camera.position.set(1,2,10); camera.lookAt(0,0.5,0); camera.near=1; camera.far=50; camera.update();
    return camera;
}
const c=(camera:any)=>v(camera.position)+"/"+v(camera.direction)+"/"+v(camera.up)+"/"+m(camera.view);
const t=(value:any)=>v(value.translation)+"/"+n(value.rotation.x)+","+n(value.rotation.y)+","+n(value.rotation.z)+","+n(value.rotation.w)+"/"+v(value.scale);
function made(number:number):any {
    const out:any=new Transform();
    if(number>0) out.set(new Vector3(number,2,-3),new Quaternion(0,number,1,1).nor(),new Vector3(1,number,0.5));
    return out;
}
export class ControllerProbe {
    static play(script:string):string {
        let log="";
        const host=model(), c=new AnimationController(host);
        const l={onEnd(desc:any){ log+="end "+d(desc)+";"; },onLoop(desc:any){ log+="loop "+d(desc)+";"; }};
        try {
            for(const step of script.split(",")) {
                const kind=step[0];
                if(step==="pause") c.paused=!c.paused;
                else if(step==="same") c.allowSameAnimation=true;
                else if(step==="forever") c.action("turn",-1,1,l,0.2);
                else if(kind>="a") {
                    const id=step.slice(3)==="none" ? null : step.slice(3), form=Number(step[1]);
                    let got:any=null;
                    if(kind==="s") got=form===0 ? c.setAnimation(id) : form===1 ? c.setAnimation(id,-1) : form===2 ? c.setAnimation(id,l) : form===3 ? c.setAnimation(id,2,l) : form===4 ? c.setAnimation(id,3,-1.5,l) : c.setAnimation(id,0.25,0.5,2,0.5,l);
                    if(kind==="a") got=form===0 ? c.animate(id,0.25) : form===1 ? c.animate(id,l,0.25) : form===2 ? c.animate(id,2,l,0) : form===3 ? c.animate(id,-1,-2,l,0.5) : c.animate(id,0.125,-1,2,1,l,0.25);
                    if(kind==="q") got=form===0 ? c.queue(id,1,2,l,0.25) : c.queue(id,0.125,0.5,2,1,null,0.5);
                    if(kind==="k") got=form===0 ? c.action(id,1,2,l,0.25) : c.action(id,0.125,0.5,2,1,l,0.5);
                    log+=d(got)+";";
                } else c.update(Number(step));
                log+=d(c.current)+" "+d(c.queued)+" "+d(c.previous)+" "+c.inAction+n(c.queuedTransitionTime)+","+n(c.transitionCurrentTime)+","+n(c.transitionTargetTime)+";";
                const a=host.nodes.first();
                log+=a.isAnimated+m(a.localTransform)+a.getChild(0).isAnimated+m(a.getChild(0).globalTransform)+";";
            }
        } catch(e:any) { log+="!"+e.name+(e.name==="NullPointerException" ? "" : e.message); }
        return log;
    }
    static fresh(base:number):string {
        const host=model();
        if(base===1) return ""+(new BaseAnimationController(host).target===host);
        const c=new AnimationController(host);
        return ""+(c.target===host)+d(c.current)+d(c.queued)+d(c.previous)+c.paused+c.inAction+c.allowSameAnimation+c.transitionTargetTime.toFixed(1);
    }
    static look(script:string):string {
        begin();
        let out="";
        try {
            const eye=camera(), it=new CameraInputController(eye);
            for(const line of script.split(";")) {
                const step=line.split(" "), at=step.map(Number), name=step[0];
                if(name==="fields") out+=it.activateKey+","+it.alwaysScroll+it.autoUpdate+it.backwardKey+(it.camera===eye)+it.forwardButton+","+it.forwardKey+it.forwardTarget+n(it.pinchZoomFactor)+","+n(it.rotateAngle)+","+it.rotateButton+","+it.rotateLeftKey+","+it.rotateRightKey+","+n(it.scrollFactor)+it.scrollTarget+v(it.target)+it.translateButton+it.translateTarget+n(it.translateUnits);
                if(name==="change") { it.forwardKey=7; it.backwardKey=8; it.rotateLeftKey=9; it.rotateRightKey=10; it.rotateButton=3; it.translateButton=4; it.forwardButton=5; it.scrollFactor=0.3; it.scrollTarget=true; it.translateUnits=3; it.rotateAngle=90; it.translateTarget=false; it.forwardTarget=false; it.target.set(1,1,1); it.pinchZoomFactor=2; }
                if(name==="fixed") it.autoUpdate=false;
                if(name==="follow") it.scrollTarget=true;
                if(name==="key") { it.activateKey=at[1]; it.alwaysScroll=false; }
                if(name==="invert") it.setInvertedControls(at[1]===1);
                if(name==="down") out+=it.touchDown(at[1],at[2],at[3],at[4]);
                if(name==="drag") out+=it.touchDragged(at[1],at[2],at[3]);
                if(name==="up") out+=it.touchUp(at[1],at[2],at[3],at[4]);
                if(name==="scroll") out+=it.scrolled(at[1],at[2]);
                if(name==="zoom") out+=it.zoom(at[1]);
                if(name==="press") out+=it.keyDown(at[1]);
                if(name==="release") out+=it.keyUp(at[1]);
                if(name==="update") it.update();
                out+=c(eye)+v(it.target)+";";
            }
        } catch(e:any) { out+="!"+e.name; }
        end();
        return out;
    }
    static walk(script:string):string {
        begin();
        let out="";
        try {
            const eye=camera(), it=new FirstPersonCameraController(eye);
            for(const line of script.split(";")) {
                const step=line.split(" "), at=step.map(Number), name=step[0];
                if(name==="fields") out+=it.autoUpdate+""+it.backwardKey+","+it.downKey+","+it.forwardKey+","+it.strafeLeftKey+","+it.strafeRightKey+","+it.upKey;
                if(name==="change") { it.backwardKey=8; it.downKey=11; it.forwardKey=7; it.strafeLeftKey=9; it.strafeRightKey=10; it.upKey=12; it.autoUpdate=false; }
                if(name==="fixed") it.autoUpdate=false;
                if(name==="velocity") it.setVelocity(at[1]);
                if(name==="degrees") it.setDegreesPerPixel(at[1]);
                if(name==="moved") { movedX=at[1]; movedY=at[2]; }
                if(name==="drag") out+=it.touchDragged(at[1],at[2],at[3]);
                if(name==="press") out+=it.keyDown(at[1]);
                if(name==="release") out+=it.keyUp(at[1]);
                if(name==="update") it.update();
                if(name==="move") it.update(at[1]);
                out+=c(eye)+";";
            }
        } catch(e:any) { out+="!"+e.name; }
        end();
        return out;
    }
    static pose(action:string,number:number):string {
        const a=made(number), b=made(3);
        let got:any=null;
        if(action==="init") return t(new Transform());
        if(action==="idt") got=a.idt();
        if(action==="reset") a.reset();
        if(action==="set") got=a.set(b);
        if(action==="setParts") got=a.set(b.translation,b.rotation,b.scale);
        if(action==="lerp") got=a.lerp(b,number/4);
        if(action==="lerpParts") got=a.lerp(b.translation,b.rotation,b.scale,number/4);
        if(action==="toMatrix4") { const out=new Matrix4(); return (a.toMatrix4(out)===out)+m(out); }
        if(action==="toString") return new Transform().toString();
        if(action==="translation") a.translation.x+=5;
        if(action==="rotation") a.rotation.idt();
        if(action==="scale") a.scale.scl(2);
        return t(a)+(got===a);
    }
    static identity(name:string):string {
        begin();
        const eye=camera(), controller=new AnimationController(model());
        controller.setAnimation("walk");
        const all:any[]=[controller,new BaseAnimationController(model()),new CameraInputController(eye),new FirstPersonCameraController(eye),controller.current,new Transform()];
        const types:any[]=[AnimationController,BaseAnimationController,CameraInputController,FirstPersonCameraController,AnimationController.AnimationDesc,Transform,AnimationController.AnimationListener];
        const type=types[["animation","base","camera","walk","desc","pose","listener"].indexOf(name)];
        let out=ClassReflection.getSimpleName(type)+ClassReflection.isMemberClass(type)+ClassReflection.isStaticClass(type);
        for(const value of all) out+=ClassReflection.isInstance(type,value);
        end();
        return out;
    }
}
'''
