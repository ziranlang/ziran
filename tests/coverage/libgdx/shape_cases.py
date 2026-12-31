"""ShapeRenderer, ImmediateModeRenderer20 and Scene2D debug outlines at the GL20 boundary."""
from pathlib import Path
import re
from label_cases import ts as convert

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.graphics.'
GL = G+'glutils.'
SHAPES, IMM, IMM20, PROGRAM, KIND = GL+'ShapeRenderer', GL+'ImmediateModeRenderer', GL+'ImmediateModeRenderer20', GL+'ShaderProgram', GL+'ShapeRenderer$ShapeType'
COLOR, M4, V2, V3 = G+'Color', 'com.badlogic.gdx.math.Matrix4', 'com.badlogic.gdx.math.Vector2', 'com.badlogic.gdx.math.Vector3'
S = 'com.badlogic.gdx.scenes.scene2d.'
IMPORTS = [SHAPES, IMM, IMM20]
TRACE = 'var g=new ShapeTrace(); g.begin(); '
END = 'var out=g.log; g.end(); return out;'
RED, BLUE = 'new Color(1,0,0,1)', 'new Color(0,0.25f,1,0.5f)'


def floats(count, *more):
    return ','.join(['float']*count+list(more))


def shape(body, kind='Line', limit=400, only='true'):
    return TRACE + f'var s=new ShapeRenderer({limit}); s.setColor(0.5f,1,0.25f,1); g.log=""; g.only={only}; s.begin(ShapeType.{kind}); {body} s.end(); {END}'


def drawing():
    colors = f',{RED},{BLUE}'
    calls = [
        (f'point({floats(3)})', ['s.point(1,2,3); s.point(-4,5.5f,0);']),
        (f'line({floats(4)})', ['s.line(1,2,30,4);', 's.line(3,3,3,3);']),
        (f'line({floats(6)})', ['s.line(1,2,3,40,5,6);']),
        (f'line({floats(4, COLOR, COLOR)})', [f's.line(1,2,30,4{colors});']),
        (f'line({floats(6, COLOR, COLOR)})', [f's.line(1,2,3,40,5,6{colors});']),
        (f'line({V2},{V2})', ['s.line(new Vector2(1,2),new Vector2(3,9));']),
        (f'line({V3},{V3})', ['s.line(new Vector3(1,2,3),new Vector3(3,9,-5));']),
        (f'triangle({floats(6)})', ['s.triangle(0,0,10,1,4,8);']),
        (f'triangle({floats(6, COLOR, COLOR, COLOR)})', [f's.triangle(0,0,10,1,4,8{colors},{RED});']),
        (f'rect({floats(4)})', ['s.rect(1,2,30,40);', 's.rect(1,2,-3,-4);']),
        (f'rect({floats(4, COLOR, COLOR, COLOR, COLOR)})', [f's.rect(1,2,30,40{colors}{colors});']),
        (f'rect({floats(9)})', ['s.rect(1,2,5,6,30,40,1,1,0);', 's.rect(1,2,5,6,30,40,2,0.5f,30);', 's.rect(1,2,0,0,30,40,1,1,90);']),
        (f'rect({floats(9, COLOR, COLOR, COLOR, COLOR)})', [f's.rect(1,2,5,6,30,40,2,0.5f,-75{colors}{colors});']),
        (f'rectLine({floats(5)})', ['s.rectLine(1,2,30,14,3);', 's.rectLine(4,4,4,4,3);']),
        (f'rectLine({floats(5, COLOR, COLOR)})', [f's.rectLine(1,2,30,14,3{colors});']),
        (f'rectLine({V2},{V2},float)', ['s.rectLine(new Vector2(1,2),new Vector2(-3,9),2);']),
        (f'box({floats(6)})', ['s.box(1,2,3,40,50,60);']),
        (f'x({floats(3)})', ['s.x(5,6,2);']),
        (f'x({V2},float)', ['s.x(new Vector2(5,6),2);']),
        (f'arc({floats(5)})', ['s.arc(5,6,20,30,90);', 's.arc(5,6,2,0,10);']),
        (f'arc({floats(5, "int")})', ['s.arc(5,6,20,30,90,4);', 's.arc(5,6,20,-30,-200,3);', 's.arc(1,2,3,4,5,0);']),
        (f'circle({floats(3)})', ['s.circle(5,6,20);', 's.circle(5,6,0);']),
        (f'circle({floats(3, "int")})', ['s.circle(5,6,20,5);', 's.circle(5,6,20,1);', 's.circle(5,6,20,-1);']),
        (f'ellipse({floats(4)})', ['s.ellipse(5,6,20,10);', 's.ellipse(5,6,2,30);']),
        (f'ellipse({floats(4, "int")})', ['s.ellipse(5,6,20,10,5);', 's.ellipse(5,6,20,10,0);']),
        (f'ellipse({floats(5)})', ['s.ellipse(5,6,20,10,30.5f);', 's.ellipse(5,6,2,30,-15.25f);']),
        (f'ellipse({floats(5, "int")})', ['s.ellipse(5,6,20,10,30,5);', 's.ellipse(5,6,20,10,-90.5f,3);', 's.ellipse(5,6,20,10,0,0);']),
        (f'cone({floats(5)})', ['s.cone(1,2,3,9,20);']),
        (f'cone({floats(5, "int")})', ['s.cone(1,2,3,9,20,4);', 's.cone(1,2,3,9,20,0);']),
        (f'curve({floats(8, "int")})', ['s.curve(1,2,10,30,40,-5,50,6,4);', 's.curve(0,0,1,1,2,2,3,3,1);']),
        ('polygon(float[])', ['s.polygon(new float[]{0,0,10,1,12,9,3,8});', 's.polygon(new float[]{0,0,1,1});', 's.polygon(new float[]{0,0,1,1,2,2,3});']),
        ('polygon(float[],int,int)', ['s.polygon(new float[]{0,0,10,1,12,9,3,8},0,6);', 's.polygon(new float[]{0,0,10,1,12,9,3,8,5,5},2,6);']),
        ('polyline(float[])', ['s.polyline(new float[]{0,0,10,1,12,9});', 's.polyline(new float[]{0,0});', 's.polyline(new float[]{0,0,1,1,2});']),
        ('polyline(float[],int,int)', ['s.polyline(new float[]{0,0,10,1,12,9,3,8},2,4);']),
    ]
    for method, bodies in calls:
        for body in bodies:
            for kind in ('Point', 'Line', 'Filled'):
                yield SHAPES, method, shape(f'try {{ {body} }} catch(Exception e) {{ g.log+=e.getMessage(); }}', kind)
        yield SHAPES, method, shape(f's.setAutoShapeType(true); try {{ {bodies[0]} }} catch(Exception e) {{ g.log+=e.getMessage(); }} g.log+=s.getCurrentType();', 'Point')
        yield SHAPES, method, shape(f's.line(0,0,1,1); try {{ {bodies[0]} }} catch(Exception e) {{ g.log+=e.getMessage(); }}', 'Line', 60)


def state():
    make = TRACE + 'var s=new ShapeRenderer(20); '
    for method, make_one in (('<init>()', 'new ShapeRenderer()'), ('<init>(int)', 'new ShapeRenderer(12)'), (f'<init>(int,{PROGRAM})', 'new ShapeRenderer(12,new ShaderProgram("attribute vec4 a_position;","uniform mat4 u_projModelView;"))')):
        run = TRACE + f'var s={make_one}; '
        yield SHAPES, method, run + END
        yield SHAPES, method, run + 'g.log+=s.getRenderer().getMaxVertices()+g.matrix(s.getProjectionMatrix())+g.matrix(s.getTransformMatrix())+s.getColor()+s.isDrawing(); ' + END
        yield SHAPES, 'dispose()', run + 'g.log=""; s.dispose(); ' + END
        yield SHAPES, method, run + 'g.log=""; s.begin(ShapeType.Line); s.line(1,2,3,4); s.end(); ' + END
    yield SHAPES, 'getRenderer()', make + 'var r=s.getRenderer(); s.begin(ShapeType.Line); s.line(1,2,3,4); var n=r.getNumVertices(); s.flush(); g.log=n+"/"+r.getNumVertices()+(s.getRenderer()==r); ' + END
    tail = 'g.log+=s.isDrawing()+"/"+s.getCurrentType(); ' + END
    guard = 'try {{ {} }} catch(Exception e) {{ g.log+=e.getMessage(); }} '
    for auto in ('true', 'false'):
        run = make + f's.setAutoShapeType({auto}); g.log=""; g.only=true; '
        for step in ('s.begin(); ', 's.begin(); s.line(1,2,3,4); s.end(); ', 's.begin(); s.begin(); '):
            yield SHAPES, 'begin()', run + guard.format(step) + tail
            yield SHAPES, 'setAutoShapeType(boolean)', run + guard.format(step) + tail
        for kind in ('Point', 'Line', 'Filled'):
            yield SHAPES, f'begin({KIND})', run + guard.format(f's.begin(ShapeType.{kind}); s.rect(1,2,3,4);') + tail
            yield SHAPES, f'set({KIND})', run + guard.format(f's.begin(ShapeType.Line); s.line(1,2,3,4); s.set(ShapeType.{kind}); s.rect(1,2,3,4);') + tail
            yield SHAPES, f'set({KIND})', run + guard.format(f's.set(ShapeType.{kind});') + tail
            yield SHAPES, 'getCurrentType()', run + f's.begin(ShapeType.{kind}); var one=s.getCurrentType()==ShapeType.{kind}; s.end(); g.log+=one+""+(s.getCurrentType()==null); ' + END
            yield SHAPES, 'isDrawing()', run + f'var one=s.isDrawing(); s.begin(ShapeType.{kind}); g.log+=one+""+s.isDrawing(); ' + END
    for step in ('s.end();', 's.begin(ShapeType.Line); s.end(); s.end();', 's.begin(ShapeType.Line); s.line(1,2,3,4); s.end(); s.begin(ShapeType.Filled); s.rect(1,2,3,4); s.end();'):
        yield SHAPES, 'end()', make + 'g.log=""; ' + step + ' ' + tail
    for step in ('s.flush();', 's.begin(ShapeType.Line); s.flush();', 's.begin(ShapeType.Line); s.line(1,2,3,4); s.flush(); s.line(5,6,7,8); s.end();'):
        yield SHAPES, 'flush()', make + 'g.log=""; ' + step + ' ' + tail
    for edit in (f's.setColor({BLUE}); ', f'var c={RED}; s.setColor(c); c.set(0,0,0,0); ', 's.setColor(1,0.5f,0,0.75f); ', 's.getColor().set(0,1,0,1); '):
        for method in (f'setColor({COLOR})' if 'setColor(new' in edit or 'setColor(c)' in edit else 'setColor(float,float,float,float)', 'getColor()'):
            yield SHAPES, method, make + edit + 'g.log=""; g.only=true; s.begin(ShapeType.Line); s.line(1,2,3,4); s.end(); g.log+=s.getColor(); ' + END
    moves = {f'translate({floats(3)})': 's.translate(3,4,5); ', f'rotate({floats(4)})': 's.rotate(0,0,1,30); ', f'scale({floats(3)})': 's.scale(2,3,4); ', 'identity()': 's.identity(); ',
             f'setTransformMatrix({M4})': 's.setTransformMatrix(new Matrix4().setToTranslation(7,8,9)); ', f'setProjectionMatrix({M4})': 's.setProjectionMatrix(new Matrix4().setToScaling(2,3,4)); ',
             'updateMatrices()': 's.getTransformMatrix().setToTranslation(1,2,3); s.updateMatrices(); ', 'getTransformMatrix()': 's.getTransformMatrix().setToTranslation(1,2,3); ', 'getProjectionMatrix()': 's.getProjectionMatrix().setToScaling(1,2,3); '}
    for method, step in moves.items():
        both = 'g.log+=g.matrix(s.getTransformMatrix())+g.matrix(s.getProjectionMatrix()); ' + END
        yield SHAPES, method, make + 's.translate(1,1,0); s.scale(2,2,2); ' + step + 'g.log=""; s.begin(ShapeType.Line); s.line(1,2,3,4); s.end(); ' + both
        yield SHAPES, method, make + 'g.log=""; s.begin(ShapeType.Line); s.line(1,2,3,4); ' + step + 's.line(5,6,7,8); s.end(); ' + both


def immediate():
    options = ('false,true,0', 'true,true,0', 'true,false,1', 'false,true,2', 'false,false,0')
    for args in options:
        run = TRACE + f'var r=new ImmediateModeRenderer20(6,{args}); '
        sign = 'boolean,boolean,int'
        yield IMM20, f'<init>(int,{sign})', run + END
        yield IMM20, f'<init>({sign})', TRACE + f'var r=new ImmediateModeRenderer20({args}); g.log+=r.getMaxVertices(); ' + END
        yield IMM20, f'createDefaultShader({sign})', TRACE + f'var p=ImmediateModeRenderer20.createDefaultShader({args}); g.log=g.line(p.getVertexShaderSource()+p.getFragmentShaderSource()); ' + END
        yield IMM20, f'<init>(int,{sign},{PROGRAM})', TRACE + f'var p=ImmediateModeRenderer20.createDefaultShader({args}); g.log=""; var r=new ImmediateModeRenderer20(6,{args},p); r.dispose(); g.log+=(r.getShader()==p); ' + END
        for owner, cast in ((IMM20, 'r'), (IMM, 'm')):
            start = run + 'ImmediateModeRenderer m=r; g.log=""; '
            fill = f'{cast}.begin(new Matrix4().setToTranslation(1,2,3),4); {cast}.color(0.5f,0.25f,1,1); {cast}.normal(0,1,0.5f); {cast}.texCoord(0.25f,0.75f); {cast}.vertex(1,2,3); '
            more = f'{cast}.color({RED}); {cast}.vertex(4,5,6); {cast}.color(Color.toFloatBits(0.5f,1,0.25f,1)); {cast}.vertex(7,8,9); '
            methods = {f'begin({M4},int)': '', f'color({COLOR})': '', 'color(float)': '', f'color({floats(4)})': '', f'normal({floats(3)})': '', f'texCoord({floats(2)})': '', f'vertex({floats(3)})': '', 'getNumVertices()': f'g.log+={cast}.getNumVertices(); ', 'getMaxVertices()': f'g.log+={cast}.getMaxVertices(); '}
            for method, extra in methods.items():
                yield owner, method, start + fill + more + extra + f'{cast}.end(); g.log+={cast}.getNumVertices(); ' + END
            yield owner, 'flush()', start + fill + f'{cast}.flush(); {cast}.vertex(9,9,9); {cast}.flush(); {cast}.flush(); ' + END
            yield owner, 'end()', start + f'{cast}.end(); ' + fill + f'{cast}.end(); ' + END
            yield owner, 'dispose()', start + f'{cast}.dispose(); ' + END
        yield IMM20, 'getShader()', run + 'g.log=""+(r.getShader()!=null)+r.getShader().isCompiled(); ' + END
        yield IMM20, f'setShader({PROGRAM})', run + 'g.log=""; var p=new ShaderProgram("attribute vec4 a_position;","uniform mat4 u_projModelView;"); r.setShader(p); g.log+=(r.getShader()==p); r.dispose(); ' + END
    yield IMM20, f'createDefaultShader({sign})', TRACE + 'g.fail=true; try { ImmediateModeRenderer20.createDefaultShader(false,true,0); } catch(Exception e) { g.log=g.line(e.getMessage()); } ' + END


def outlines():
    start = TRACE + 'g.only=true; var s=new ShapeRenderer(200); s.setAutoShapeType(true); '
    tree = ('var a=new Actor(); a.setBounds(3,4,20,10); a.setOrigin(5,2); var b=new Actor(); b.setBounds(30,8,6,7); '
            'var p=new Group(); p.setBounds(50,60,70,80); p.addActor(a); p.addActor(b); ')
    draw = 's.begin(); {}.drawDebug(s); s.end(); g.log+=s.getColor()+g.matrix(s.getTransformMatrix()); ' + END
    for edit in ('', 'a.debug(); ', 'a.debug(); a.setRotation(30); a.setScale(2,0.5f); '):
        yield S+'Actor', f'drawDebug({SHAPES})', start + tree + edit + draw.format('a')
    for edit in ('a.debug(); ', 'p.debug(); ', 'p.debugAll(); ', 'p.debugAll(); b.setVisible(false); ', 'p.setTransform(false); p.debugAll(); ', 'p.debugAll(); p.setRotation(90); p.setScale(2); a.setRotation(10); ',
                 'var q=new Group(); q.setBounds(1,2,3,4); q.addActor(p); p=q; p.debugAll(); ', 'var q=new Group(); q.setPosition(5,5); q.setTransform(false); q.addActor(p); p=q; p.debugAll(); '):
        yield S+'Group', f'drawDebug({SHAPES})', start + tree + edit + draw.format('p')
    for kind in ('HorizontalGroup', 'VerticalGroup'):
        yield S+'Group', f'drawDebug({SHAPES})', start + tree + f'var h=new {kind}(); h.pad(1,2,3,4); h.setBounds(9,9,100,90); h.addActor(p); h.debugAll(); ' + draw.format('h')
    stage = 'var view=new ViewTrace(); view.prepare(); g.install(); var trace=new TextureTrace(); var stage=new Stage(new FitViewport(320,180),trace.batch(new Color())); '
    for edit in ('', 'c.setTransform(true); ', 'c.setTransform(true); c.setClip(true); ', 'c.setTransform(true); c.setClip(true); c.setBackground(back); '):
        yield UI+'Container', f'drawDebug({SHAPES})', start + stage + tree + 'var back=new BaseDrawable(); back.setPadding(2,3,4,5); var c=new Container<Actor>(); c.setActor(p); c.size(40,30); c.setBounds(5,6,100,90); stage.addActor(c); ' + edit + 'c.debugAll(); ' + draw.format('c')
        for mode in ('table', 'cell', 'actor', 'all', 'none'):
            if mode in ('table', 'all') or not edit:
                yield UI+'Table', f'drawDebug({SHAPES})', start + stage + tree + 'var back=new BaseDrawable(); back.setPadding(2,3,4,5); var c=new Table(); c.pad(1,2,3,4); c.add(p).size(40,30).pad(2); c.add(new Actor()).size(9).row(); c.add(new Actor()).colspan(2).size(12,8).left(); c.setBounds(5,6,150,120); stage.addActor(c); ' + edit + f'c.debug(Debug.{mode}); c.validate(); ' + draw.format('c')
    yield UI+'Table', f'drawDebug({SHAPES})', start + tree + 'var c=new Table(); c.add(a).size(10); c.setSize(50,40); c.debug(); c.validate(); c.setDebug(false); ' + draw.format('c')
    yield UI+'Table', f'drawDebug({SHAPES})', start + tree + 'var c=new Table(); var inner=new Table(); inner.add(a).size(10); c.add(inner).grow(); c.setSize(50,40); c.debugAll(); c.validate(); ' + draw.format('c')
    for edit in ('', 'c.setScrollY(20); c.updateVisualScroll(); ', 'c.setPosition(400,0); '):
        yield UI+'ScrollPane', f'drawDebug({SHAPES})', start + stage + tree + 'p.setSize(300,400); var c=new ScrollPane(p); c.setBounds(5,6,100,90); stage.addActor(c); c.validate(); ' + edit + 'c.debugAll(); ' + draw.format('c')
    run = TRACE + stage + tree + 'stage.addActor(p); stage.getViewport().update(640,360,true); g.log=""; '
    for flag in ('true', 'false'):
        yield S+'Stage', 'setDebugInvisible(boolean)', run + f'stage.setDebugInvisible({flag}); a.setVisible(false); p.debugAll(); stage.draw(); ' + END
        yield S+'Stage', 'setDebugAll(boolean)', run + f'a.setDebug(true); stage.setDebugAll({flag}); g.only=true; stage.draw(); stage.setDebugAll(false); stage.draw(); g.log+=a.getDebug(); ' + END
        yield S+'Stage', 'dispose()', run + f'p.setDebug({flag}); a.setDebug(true); stage.draw(); g.log=""; stage.dispose(); ' + END
    yield S+'Stage', 'getDebugColor()', run + 'g.only=true; stage.getDebugColor().set(1,0,0,1); a.setDebug(true); stage.draw(); ' + END


UI = S+'ui.'


def fixtures():
    yield from drawing()
    yield from state()
    yield from immediate()
    yield from outlines()


def type_checks():
    for owner in (SHAPES, IMM, IMM20):
        yield owner, '@type', f'shape{owner.split(".")[-1]}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'rendererCase{i}()'


def ts(body):
    text = convert(body).replace('ImmediateModeRenderer m=r;', 'const m:ImmediateModeRenderer=r;').replace('Container<Actor>', 'Container')
    return re.sub(r'new float\[\]\{([^}]*)\}', r'[\1]', text)


def helpers(language):
    java = language == 'java'
    values = {'ShapeRenderer': ('new ShapeRenderer(9)', 'new ShapeRenderer(9).getRenderer()'), 'ImmediateModeRenderer20': ('new ShapeRenderer(9).getRenderer()', 'new ShapeRenderer(9)')}
    values['ImmediateModeRenderer'] = values['ImmediateModeRenderer20']
    for name, (value, other) in values.items():
        if java:
            yield f'static Object shape{name}Type() {{ {TRACE} Object wide={value}; Object other={other}; g.end(); return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function shape{name}Type() {{ {TRACE} const wide:unknown={value}; const other:unknown={other}; g.end(); return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},other); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object rendererCase{i}() {{ {body} }}\n' if java else f'function rendererCase{i}():any {{ {ts(body)} }}\n'


JAVA = '''package probes;
import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.Graphics;
import com.badlogic.gdx.backends.headless.mock.graphics.MockGraphics;
import com.badlogic.gdx.graphics.GL20;
import com.badlogic.gdx.graphics.GL30;
import com.badlogic.gdx.graphics.Mesh;
import com.badlogic.gdx.graphics.glutils.ShaderProgram;
import com.badlogic.gdx.math.Matrix4;
import com.badlogic.gdx.scenes.scene2d.Stage;
import java.lang.reflect.Proxy;
import java.nio.ByteBuffer;
import java.nio.IntBuffer;
import java.util.ArrayList;
/** Records GL20 calls and prints vertices with the layout the program gave them. */
public class ShapeTrace {
    public String log = "";
    public boolean only, fail;
    private int next = 5;
    private float[] data = {};
    private int[] indices = {};
    private int colorAt = -1, stride = 4;
    private final ArrayList<String> attributes = new ArrayList<>(), uniforms = new ArrayList<>();
    private Graphics graphics; private GL20 gl, gl20; private GL30 gl30; private boolean debug; private GL20 driver;
    private static boolean debugging(Boolean value) {
        try {
            var field = Stage.class.getDeclaredField("debug");
            field.setAccessible(true);
            var old = field.getBoolean(null);
            if (value != null) field.setBoolean(null, value);
            return old;
        } catch (ReflectiveOperationException e) { throw new RuntimeException(e); }
    }
    public String line(String text) { return text.replace('\\n', '|'); }
    public String matrix(Matrix4 m) {
        String text = "[";
        for (float value : m.val) text += Math.round((double)value * 100000) + ",";
        return text + "]";
    }
    private void names(String text, String word, ArrayList<String> list) {
        for (String part : text.split(";")) {
            String line = part.trim();
            if (line.startsWith(word)) list.add(line.substring(line.lastIndexOf(' ') + 1));
        }
    }
    private void draw(String name, int type, int first, int count, int[] order) {
        log += name + "/" + type + "/" + first + "/" + count + ":";
        for (int at = 0; at < count * stride; at++) {
            int vertex = first + at / stride, i = (order == null ? vertex : order[vertex]) * stride + at % stride;
            log += (i % stride == colorAt ? "#" + Float.floatToRawIntBits(data[i]) : Math.abs(data[i]) > 1e9f ? "huge" : "" + Math.round((double)data[i] * 1000)) + (i % stride == stride - 1 ? " " : ",");
        }
    }
    private int[] shorts(java.nio.ShortBuffer buffer) {
        var values = new int[buffer.limit()];
        for (int i = 0; i < values.length; i++) values[i] = buffer.get(i);
        return values;
    }
    public void begin() {
        graphics = Gdx.graphics; gl = Gdx.gl; gl20 = Gdx.gl20; gl30 = Gdx.gl30;
        debug = debugging(null);
        Gdx.graphics = new MockGraphics() { public int getWidth() { return 640; } public int getHeight() { return 360; } public int getBackBufferWidth() { return 640; } public int getBackBufferHeight() { return 360; } };
        ShaderProgram.pedantic = true; ShaderProgram.prependVertexCode = ""; ShaderProgram.prependFragmentCode = "";
        driver = (GL20)Proxy.newProxyInstance(GL20.class.getClassLoader(), new Class<?>[] {GL20.class}, (p, m, a) -> {
            String name = m.getName();
            if (name.equals("glDrawArrays")) { draw(name, (Integer)a[0], (Integer)a[1], (Integer)a[2], null); return null; }
            if (name.equals("glDrawElements")) {
                int offset = 0;
                if (a[3] instanceof java.nio.ShortBuffer) indices = shorts((java.nio.ShortBuffer)a[3]); else offset = (Integer)a[3] / 2;
                draw(name, (Integer)a[0], offset, (Integer)a[1], indices); return null;
            }
            if (name.equals("glGetString")) return "";
            if (!only) {
                log += name;
                for (int i = 0; a != null && i < a.length; i++) {
                    if (a[i] instanceof float[]) log += matrix(new Matrix4((float[])a[i]));
                    else if (!(a[i] instanceof java.nio.Buffer)) log += "/" + (a[i] instanceof String ? line((String)a[i]) : a[i]);
                }
                log += ";";
            }
            switch (name) {
            case "glCreateShader": case "glCreateProgram": case "glGenBuffer": case "glGenTexture": return next++;
            case "glShaderSource": names((String)a[1], "attribute", attributes); names((String)a[1], "uniform", uniforms); return null;
            case "glGetShaderiv": ((IntBuffer)a[2]).put(0, fail ? 0 : 1); return null;
            case "glGetProgramiv": ((IntBuffer)a[2]).put(0, (Integer)a[1] == GL20.GL_ACTIVE_UNIFORMS ? uniforms.size() : (Integer)a[1] == GL20.GL_ACTIVE_ATTRIBUTES ? attributes.size() : 1); return null;
            case "glGetShaderInfoLog": case "glGetProgramInfoLog": return "no log";
            case "glGetActiveAttrib": case "glGetActiveUniform": ((IntBuffer)a[2]).put(0, 1); ((IntBuffer)a[3]).put(0, 5126); return (name.endsWith("Attrib") ? attributes : uniforms).get((Integer)a[1]);
            case "glGetAttribLocation": return attributes.indexOf(a[1]);
            case "glGetUniformLocation": return uniforms.indexOf(a[1]);
            case "glBufferData":
                if ((Integer)a[0] == GL20.GL_ELEMENT_ARRAY_BUFFER) {
                    var saved = ((ByteBuffer)a[2]).duplicate().order(java.nio.ByteOrder.nativeOrder()); saved.position(0);
                    indices = shorts(saved.asShortBuffer()); return null;
                }
                var floats = ((ByteBuffer)a[2]).duplicate().order(java.nio.ByteOrder.nativeOrder()).position(0).asFloatBuffer();
                data = new float[(Integer)a[1] / 4]; floats.get(data); colorAt = -1; return null;
            case "glVertexAttribPointer":
                stride = (Integer)a[4] / 4;
                int at = a[5] instanceof java.nio.Buffer ? ((java.nio.Buffer)a[5]).position() : (Integer)a[5];
                if (a[5] instanceof java.nio.FloatBuffer) {
                    var values = ((java.nio.FloatBuffer)a[5]).duplicate(); values.position(0); data = new float[values.limit()]; values.get(data);
                    log += "@" + at * 4;
                } else if (a[5] instanceof ByteBuffer) log += "@" + at;
                if ((Integer)a[2] == GL20.GL_UNSIGNED_BYTE) colorAt = at / 4;
                return null;
            default: return null;
            }
        });
        install();
    }
    public void install() { Gdx.gl = driver; Gdx.gl20 = driver; Gdx.gl30 = null; }
    public void end() { Mesh.clearAllMeshes(Gdx.app); ShaderProgram.clearAllShaderPrograms(Gdx.app); Gdx.graphics = graphics; Gdx.gl = gl; Gdx.gl20 = gl20; Gdx.gl30 = gl30; debugging(debug); }
}
'''
TS = '''
const near=(value:number)=>Math.abs(value)>1e9 ? "huge" : ""+Math.round(value*1000);
export class ShapeTrace {
    log=""; only=false; fail=false; debug=false;
    next=5; data:number[]=[]; indices:number[]=[]; colorAt=-1; stride=4;
    attributes:string[]=[]; uniforms:string[]=[];
    gl:any=null; gl20:any=null; gl30:any=null; driver:any=null;
    line(text:string){ return text.split("\\n").join("|"); }
    matrix(m:any){ return this.values(m.val); }
    values(list:number[]){ let text="["; for(const value of list) text+=Math.round(value*100000)+","; return text+"]"; }
    names(text:string,word:string,list:string[]){
        for(const part of text.split(";")){
            const line=part.trim();
            if(line.startsWith(word)) list.push(line.substring(line.lastIndexOf(" ")+1));
        }
    }
    draw(name:string,type:number,first:number,count:number,order:number[]|null){
        this.log+=name+"/"+type+"/"+first+"/"+count+":";
        for(let at=0;at<count*this.stride;at++){
            const vertex=first+Math.floor(at/this.stride);
            const i=(order===null ? vertex : order[vertex]!)*this.stride+at%this.stride;
            const value=this.data[i]!;
            this.log+=(i%this.stride===this.colorAt ? "#"+NumberUtils.floatToRawIntBits(value) : near(value))+(i%this.stride===this.stride-1 ? " " : ",");
        }
    }
    record(name:string,args:any[]){
        if(this.only) return;
        this.log+=name;
        for(const value of args){
            if(Array.isArray(value)) { if(name!=="glBufferData") this.log+=this.values(value); }
            else if(typeof value!=="object") this.log+="/"+(typeof value==="string" ? this.line(value) : value);
        }
        this.log+=";";
    }
    begin(){
        const view=new ViewTrace(); view.prepare();
        createSize();
        this.debug=(Stage as any).debug;
        this.gl=Gdx.gl; this.gl20=Gdx.gl20; this.gl30=Gdx.gl30;
        ShaderProgram.pedantic=true; ShaderProgram.prependVertexCode=""; ShaderProgram.prependFragmentCode="";
        const g=this;
        this.driver={
METHODS
            glDrawArrays(type:number,first:number,count:number){ g.draw("glDrawArrays",type,first,count,null); },
            glDrawElements(type:number,count:number,kind:number,offset:any){
                if(typeof offset==="number") g.draw("glDrawElements",type,offset/2,count,g.indices);
                else g.draw("glDrawElements",type,0,count,offset);
            },
            glGetString(name:number){ return ""; }
        };
        this.install();
    }
    install(){ Gdx.gl=this.driver; Gdx.gl20=this.driver; Gdx.gl30=null as any; }
    end(){ Mesh.clearAllMeshes(Gdx.app); ShaderProgram.clearAllShaderPrograms(Gdx.app); (Stage as any).debug=this.debug; Gdx.gl=this.gl; Gdx.gl20=this.gl20; Gdx.gl30=this.gl30; }
}
'''
REPLIES = {
    'glCreateShader': 'return g.next++;', 'glCreateProgram': 'return g.next++;', 'glGenBuffer': 'return g.next++;', 'glGenTexture': 'return g.next++;',
    'glShaderSource': 'g.names(a[1],"attribute",g.attributes); g.names(a[1],"uniform",g.uniforms);',
    'glGetShaderiv': 'a[2].put(0,g.fail?0:1);',
    'glGetProgramiv': 'a[2].put(0,a[1]===35718 ? g.uniforms.length : a[1]===35721 ? g.attributes.length : 1);',
    'glGetShaderInfoLog': 'return "no log";', 'glGetProgramInfoLog': 'return "no log";',
    'glGetActiveAttrib': 'a[2].put(0,1); a[3].put(0,5126); return g.attributes[a[1]];', 'glGetActiveUniform': 'a[2].put(0,1); a[3].put(0,5126); return g.uniforms[a[1]];',
    'glGetAttribLocation': 'return g.attributes.indexOf(a[1]);', 'glGetUniformLocation': 'return g.uniforms.indexOf(a[1]);',
    'glBufferData': 'if(a[0]===34963) g.indices=a[2]; else { g.data=a[2]; g.colorAt=-1; }', 'glVertexAttribPointer': 'g.stride=a[4]/4; const at=typeof a[5]==="number" ? a[5] : a[5].position; if(typeof a[5]!=="number"){ g.data=a[5].data; g.log+="@"+at; } if(a[2]===5121) g.colorAt=at/4;',
}
SILENT = ('glCompileShader', 'glAttachShader', 'glLinkProgram', 'glUseProgram', 'glDeleteShader', 'glDeleteProgram', 'glDeleteBuffer', 'glBindBuffer', 'glEnableVertexAttribArray', 'glDisableVertexAttribArray',
          'glUniformMatrix4fv', 'glUniform1i', 'glEnable', 'glDisable', 'glScissor', 'glViewport',
          'glDepthMask', 'glBlendFuncSeparate', 'glBindTexture', 'glActiveTexture', 'glTexImage2D', 'glTexParameteri', 'glTexParameterf', 'glDeleteTexture')


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/ShapeTrace.java').write_text(JAVA)
    methods = ''.join(f'            {name}(...a:any[]):any{{ g.record("{name}",a); {REPLIES.get(name, "")} }},\n' for name in (*REPLIES, *SILENT))
    source = TS.replace('METHODS\n', methods).replace('        createSize();\n', '')
    M = f'"{ROOT}/modules/gdx/'
    (directory/'shapes.ts').write_text(f'import {{Stage}} from {M}scene.c";\nimport {{Gdx}} from {M}game.c";\nimport {{Mesh}} from {M}records.c";\nimport {{ShaderProgram}} from {M}contracts.c";\nimport {{NumberUtils}} from {M}color.c";\nimport {{ViewTrace}} from "./views.ts";\n' + source)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ShapeTrace shapes.ts\n')
    java = 'import probes.ShapeTrace;\n' + ''.join(f'import {owner};\n' for owner in IMPORTS)
    return java, f'import {{ShapeTrace}} from "./shapes.ts";\nimport {{ShapeRenderer, ImmediateModeRenderer, ImmediateModeRenderer20}} from {M}shapes.c";\n'
