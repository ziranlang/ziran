"""Runtime classes: names, nesting and which classes each object is an instance of.
Also Screen, TextInputWrapper and the form encoding of HTTP parameters."""
from pathlib import Path

from service_cases import simple, ts as service_ts

ROOT = Path(__file__).resolve().parents[3]
GDX = 'com.badlogic.gdx.'
A, D, V, U = 'assets.loaders.', 'graphics.g3d.', 'graphics.g3d.particles.values.', 'utils.viewport.'
SCREEN, WRAPPER = GDX + 'Screen', GDX + 'input.TextInputWrapper'
FORM, BUILDER = GDX + 'net.HttpParametersUtils', GDX + 'net.HttpRequestBuilder'

# Class, ZX module, Java value and TypeScript value. No value: it has no public instance on ZX.
SAME = {
    'Gdx': 'game', 'Input$Buttons': 'contracts', 'Input$Keys': 'contracts', 'Net$HttpMethods': 'contracts', 'Version': 'contracts', 'Application': 'contracts',
    'graphics.Colors': 'records', 'graphics.VertexAttributes$Usage': 'contracts', 'graphics.g2d.Gdx2DPixmap': 'contracts', D + 'loader.G3dModelLoader': 'contracts', D + 'utils.DefaultTextureBinder': 'contracts',
    'graphics.glutils.HdpiUtils': 'game', 'graphics.profiling.GLErrorListener': 'gl', 'graphics.profiling.GLInterceptor': 'gl', 'graphics.GL20': 'gl', 'graphics.GL30': 'gl', 'graphics.GL31': 'gl', 'graphics.GL32': 'gl',
    'input.RemoteSender': 'contracts', 'math.GeometryUtils': 'gdx', 'net.HttpRequestHeader': 'contracts', 'net.HttpResponseHeader': 'contracts', 'net.HttpParametersUtils': 'records', 'scenes.scene2d.utils.UIUtils': 'scene',
    'utils.Base64Coder': 'records', 'utils.reflect.ClassReflection': 'contracts',
    **{f'{D}utils.shapebuilders.{n}ShapeBuilder': 'records' for n in ('Arrow', 'Box', 'Capsule', 'Cone', 'Cylinder', 'Ellipse', 'Patch', 'Sphere')},
    'Screen': 'game', 'ApplicationListener': 'game', 'InputProcessor': 'records', 'graphics.Camera': 'vector3', D + 'Attribute': 'records', D + 'environment.BaseLight': 'records', 'math.Path': 'geometry', V + 'SpawnShapeValue': 'contracts', V + 'PrimitiveSpawnShapeValue': 'contracts',
}
PLAIN = {
    'records': ['InputAdapter', 'InputEventQueue', 'InputMultiplexer', 'Net$HttpRequest', A + 'BitmapFontLoader$BitmapFontParameter', A + 'CubemapLoader$CubemapParameter', A + 'ModelLoader$ModelParameters', A + 'ParticleEffectLoader$ParticleEffectParameter',
                A + 'ShaderProgramLoader$ShaderProgramParameter', A + 'SkinLoader$SkinParameter', A + 'TextureAtlasLoader$TextureAtlasParameter', A + 'TextureLoader$TextureParameter', 'graphics.g2d.PixmapPacker$Bounds', 'graphics.g2d.PixmapPackerIO$SaveParameters',
                'graphics.g2d.PolygonRegionLoader$PolygonRegionParameters', D + 'Attributes', D + 'Environment', D + 'Material', D + 'Model', D + 'Renderable', D + 'attributes.BlendingAttribute', D + 'attributes.DepthTestAttribute', D + 'attributes.DirectionalLightsAttribute',
                D + 'attributes.PointLightsAttribute', D + 'attributes.SpotLightsAttribute', D + 'loader.ObjLoader$ObjLoaderParameters', D + 'model.Animation', D + 'model.MeshPart', D + 'model.Node', D + 'model.NodeAnimation', D + 'model.NodePart', D + 'shaders.DefaultShader$Config',
                D + 'utils.MeshPartBuilder$VertexInfo', D + 'utils.TextureDescriptor', 'input.NativeInputConfiguration', 'maps.tiled.BaseTiledMapLoader$Parameters', 'net.HttpRequestBuilder', 'utils.JsonString'],
    'vector3': [D + 'environment.' + n for n in ('AmbientCubemap', 'DirectionalLight', 'PointLight', 'SphericalHarmonics', 'SpotLight')],
    'contracts': [V + n for n in ('CylinderSpawnShapeValue', 'EllipseSpawnShapeValue', 'GradientColorValue', 'LineSpawnShapeValue', 'NumericValue', 'ParticleValue', 'PointSpawnShapeValue', 'RangedNumericValue', 'RectangleSpawnShapeValue', 'ScaledNumericValue')] + ['utils.QuadTreeFloat'],
    'game': [U + 'ScreenViewport'],
    'collections': ['utils.SortedIntList$Node'],
}
MADE = {
    'Graphics$BufferFormat': ('records', '1,2,3,4,5,6,7,true'), A + 'resolvers.ResolutionFileResolver$Resolution': ('records', '1,2,"x"'), 'graphics.VertexAttribute': ('records', '1,3,"p"'), 'graphics.VertexAttributes': ('records', '=VertexAttribute.Position()'),
    D + 'ModelInstance': ('records', '=Model'), D + 'attributes.ColorAttribute': ('records', '=ColorAttribute.Diffuse'), D + 'attributes.FloatAttribute': ('records', '=FloatAttribute.Shininess'), D + 'attributes.IntAttribute': ('records', '=IntAttribute.CullFace'),
    D + 'attributes.TextureAttribute': ('records', '=TextureAttribute.Diffuse'), D + 'attributes.CubemapAttribute': ('records', '=CubemapAttribute.EnvironmentMap'), D + 'model.NodeKeyframe': ('records', '1,null'), V + 'MeshSpawnShapeValue$Triangle': ('contracts', '1,2,3,4,5,6,7,8,9'),
    'net.HttpStatus': ('contracts', '404'), 'utils.Base64Coder$CharMap': ('records', "'+','/'"), 'utils.BinaryHeap$Node': ('arrays', '2'), 'utils.XmlReader$Element': ('records', '"a",null'), 'utils.JsonWriter': ('records', '=writer'),
    'utils.ArrayMap$Keys': ('collections', '=map'), 'graphics.profiling.GLProfiler': ('gl', '=graphics'), U + 'ExtendViewport': ('game', '3,4'), U + 'FillViewport': ('game', '3,4'), U + 'FitViewport': ('game', '3,4'), U + 'StretchViewport': ('game', '3,4'),
    U + 'ScalingViewport': ('game', '=scaling'), U + 'Viewport': ('game', None),
    **{f'graphics.profiling.GL{n}Interceptor': ('gl', '=calls') for n in (20, 30, 31, 32)},
}
# Values of classes with an identity of their own, for the interfaces and base classes.
EXTRA = {'ScreenAdapter': 'game', 'ApplicationAdapter': 'game', 'graphics.OrthographicCamera': 'vector3', 'graphics.PerspectiveCamera': 'vector3', 'math.Bezier': 'geometry', 'math.BSpline': 'geometry', 'math.CatmullRomSpline': 'geometry', 'math.Rectangle': 'gdx'}


def classes():
    """Yields class, module, and the Java and TypeScript values."""
    for name, module in SAME.items():
        yield name, module, None, None
    for module, names in PLAIN.items():
        for name in names:
            yield name, module, f'new {GDX}{name.replace("$", ".")}()', 'new ({} as any)()'
    for name, (module, args) in MADE.items():
        full = GDX + name.replace('$', '.')
        if args is None:
            yield name, module, None, None
        elif args == '=calls':
            yield name, module, f'intercept({full}.class)', 'new ({} as any)(null,{{}} as any)'
        elif args.startswith('='):
            java, script = {'Model': (f'new {GDX}{D}Model()', 'new ({Model} as any)()'), 'writer': ('new java.io.StringWriter()', '{{write(){{}}}} as any'), 'map': (f'new {GDX}utils.ArrayMap()', 'new ArrayMap<string,string>()'), 'graphics': (GDX + 'Gdx.graphics', 'graphics'),
                            'scaling': (f'{GDX}utils.Scaling.fit,3,4', 'Scaling.fit,3,4')}.get(args[1:], (full.rsplit('.', 1)[0] + '.' + args[1:], '{' + args[1:].split('.')[0] + '}.' + args[1:].split('.', 1)[-1]))
            yield name, module, f'new {full}({java})', 'new ({} as any)(' + script + ')'
        else:
            yield name, module, f'new {full}({args})', 'new ({} as any)(' + args.replace("'+','/'", '43,47') + ')'


CLASSES = list(classes())


def bodies():
    for name in ('""', '"a b"', '"x&y=z"', '"~*-_.!()"', '"\\u00e9\\u20ac"', '"\\ud83d\\ude00"', '"\\ud83d"', '"+%/"'):
        yield FORM, 'convertHttpParameters(java.util.Map)', f'return HttpParametersUtils.convertHttpParameters(IdentityProbe.map({name},"v 1"));'
        yield FORM, 'convertHttpParameters(java.util.Map)', f'return HttpParametersUtils.convertHttpParameters(IdentityProbe.map("k",{name}));'
        yield BUILDER, 'basicAuthentication(java.lang.String,java.lang.String)', f'return IdentityProbe.header(new HttpRequestBuilder().newRequest().basicAuthentication("me",{name}).build(),"Authorization");'
        yield BUILDER, 'formEncodedContent(java.util.Map)', f'var r=new HttpRequestBuilder().newRequest().formEncodedContent(IdentityProbe.map("k",{name})).build(); return r.getContent()+IdentityProbe.header(r,"Content-Type");'
    yield FORM, 'convertHttpParameters(java.util.Map)', 'return HttpParametersUtils.convertHttpParameters(IdentityProbe.none())+"|";'
    yield FORM, 'convertHttpParameters(java.util.Map)', 'try { return HttpParametersUtils.convertHttpParameters(IdentityProbe.map("k",null)); } catch(Exception e) { return IdentityProbe.kind(e); }'
    yield BUILDER, 'formEncodedContent(java.util.Map)', 'try { new HttpRequestBuilder().formEncodedContent(IdentityProbe.none()); return "set"; } catch(Exception e) { return IdentityProbe.kind(e); }'
    yield BUILDER, 'basicAuthentication(java.lang.String,java.lang.String)', 'try { new HttpRequestBuilder().basicAuthentication("a","b"); return "set"; } catch(Exception e) { return IdentityProbe.kind(e); }'
    for field, value, back in (('defaultEncoding', 'ISO-8859-1', 'UTF-8'), ('nameValueSeparator', ': ', '='), ('parameterSeparator', '; ', '&')):
        yield FORM, field, f'return HttpParametersUtils.{field};'
        yield FORM, field, f'HttpParametersUtils.{field}="{value}"; var text=HttpParametersUtils.convertHttpParameters(IdentityProbe.map("\\u00e9","1")); HttpParametersUtils.{field}="{back}"; return text;'
    yield FORM, 'defaultEncoding', 'HttpParametersUtils.defaultEncoding="none"; try { return HttpParametersUtils.convertHttpParameters(IdentityProbe.map("a","1")); } catch(Exception e) { return IdentityProbe.kind(e); } finally { HttpParametersUtils.defaultEncoding="UTF-8"; }'
    start = 'var t=new ServiceProbe(); var g=t.game(); var a=t.screen("a"); '
    for method, body in (('show()', 'g.setScreen(a);'), ('resize(int,int)', 't.size(30,20); g.setScreen(a); g.resize(7,9);'), ('render(float)', 'g.setScreen(a); g.render();'), ('pause()', 'g.setScreen(a); g.pause();'), ('resume()', 'g.setScreen(a); g.resume();'),
                         ('hide()', 'g.setScreen(a); g.setScreen(t.screen("b"));'), ('dispose()', 'g.setScreen(a); g.dispose(); g.getScreen().dispose();')):
        yield SCREEN, method, start + body + ' t.done(); return t.log;'
    held = 'var c=new NativeInputConfiguration(); c.setTextInputWrapper(IdentityProbe.wrapper("some text",2,5)); var w=c.getTextInputWrapper(); '
    for method in ('getText', 'getSelectionStart', 'getSelectionEnd'):
        yield WRAPPER, method + '()', held + f'return IdentityProbe.held(w).{method}();'
    yield WRAPPER, 'writeResults(java.lang.String,int,int)', held + 'IdentityProbe.held(w).writeResults("new",1,3); return IdentityProbe.held(w).getText()+IdentityProbe.held(w).getSelectionStart()+IdentityProbe.held(w).getSelectionEnd();'


def type_checks():
    for i, (name, *_) in enumerate(CLASSES):
        yield GDX + name, '@type', f'IdentityProbe.type({i})'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(bodies()):
        yield owner, method, f'identityCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(bodies()):
        yield f'static Object identityCase{i}() {{ {body} }}\n' if language == 'java' else f'function identityCase{i}():any {{ {service_ts(body)} }}\n'


JAVA = r'''package probes;
import com.badlogic.gdx.Net.HttpRequest;
import com.badlogic.gdx.input.TextInputWrapper;
import com.badlogic.gdx.utils.reflect.ClassReflection;
import java.util.*;
@SuppressWarnings({"rawtypes", "unchecked"})
public class IdentityProbe {
    static final Class[] TYPES = {@TYPES@};
    static Object make(int which) throws Exception {
        switch (which) { @MAKE@ default: return null; }
    }
    static Object intercept(Class type) throws Exception {
        var made = type.getDeclaredConstructors()[0]; made.setAccessible(true); return made.newInstance(null, null);
    }
    static Object[] values;
    public static String type(int which) {
        Class type = TYPES[which];
        String text = ClassReflection.getSimpleName(type) + "," + ClassReflection.isMemberClass(type) + "," + ClassReflection.isStaticClass(type) + ":";
        if (values == null) {
            values = new Object[TYPES.length + @EXTRAS@];
            for (int i = 0; i < values.length; i++) try { values[i] = make(i); } catch (Exception e) { throw new RuntimeException(e); }
        }
        for (int i = 0; i < values.length; i++) if (ClassReflection.isInstance(type, values[i])) text += i + ",";
        return text;
    }
    public static Map<String, String> none() { return new LinkedHashMap<>(); }
    public static Map<String, String> map(String name, String value) { Map<String, String> map = none(); map.put(name, value); map.put("last one", "2"); return map; }
    public static String header(HttpRequest request, String name) { return request.getHeaders().get(name); }
    public static String kind(Exception e) { return "!" + e.getClass().getSimpleName(); }
    public static TextInputWrapper held(TextInputWrapper wrapper) { return wrapper; }
    public static TextInputWrapper wrapper(String first, int from, int to) {
        return new TextInputWrapper() {
            String text = first; int start = from, end = to;
            public String getText() { return text; }
            public int getSelectionStart() { return start; }
            public int getSelectionEnd() { return end; }
            public void writeResults(String value, int selectionStart, int selectionEnd) { text = value; start = selectionStart; end = selectionEnd; }
        };
    }
}
'''

TS = r'''
const graphics:any={getGL20(){return {};},getGL30(){return null;},getGL31(){return null;},getGL32(){return null;}};
const TYPES:any[]=[@TYPES@];
const MAKERS:any[]=[@MAKE@];
let values:any[]=[];
export class IdentityProbe {
    static type(which:number):string {
        const type=TYPES[which];
        if(values.length===0) for(const make of MAKERS) values.push(make===null ? null : make());
        let text=ClassReflection.getSimpleName(type)+","+ClassReflection.isMemberClass(type)+","+ClassReflection.isStaticClass(type)+":";
        for(let i=0;i<values.length;i++) if(ClassReflection.isInstance(type,values[i])) text+=i+",";
        return text;
    }
    static none():any { return new Map<string,string>(); }
    static map(name:string,value:string|null):any { return new Map<string,any>([[name,value],["last one","2"]]); }
    static header(request:any,name:string):any { return request.getHeaders().get(name); }
    static kind(e:any):string { return "!"+e.name; }
    static held(wrapper:any):any { return wrapper; }
    static wrapper(text:string,start:number,end:number):any {
        return {getText(){ return text; }, getSelectionStart(){ return start; }, getSelectionEnd(){ return end; }, writeResults(value:string,from:number,to:number){ text=value; start=from; end=to; }};
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    # ApplicationAdapter is abstract in Java.
    extras = [(name, module, f'new {GDX}{name}()' + ('{}' if name == 'ApplicationAdapter' else ''), 'new ({} as any)()') for name, module in EXTRA.items()]
    everything = CLASSES + extras
    alias = {name: f'C{i}' for i, (name, *_) in enumerate(everything)}
    by_simple = {simple(name): alias[name] for name, *_ in everything}
    java = JAVA.replace('@TYPES@', ', '.join(GDX + name.replace('$', '.') + '.class' for name, *_ in CLASSES)).replace('@EXTRAS@', str(len(extras)))
    java = java.replace('@MAKE@', ' '.join(f'case {i}: return {value};' for i, (_, _, value, _) in enumerate(everything) if value))
    (directory/'fixture/IdentityProbe.java').write_text(java)
    makers = ['null' if value is None else '()=>' + value.format(alias[name], **by_simple) for name, _, _, value in everything]
    module = f'{ROOT}/modules/gdx/'
    code = ''.join(f'import {{{simple(name)} as {alias[name]}}} from "{module}{file}.c";\n' for name, file, *_ in everything)
    code += f'import {{ClassReflection}} from "{module}contracts.c";\nimport {{ArrayMap}} from "{module}collections.c";\nimport {{Scaling}} from "{module}gdx.c";\n'
    code += TS.replace('@TYPES@', ','.join(alias[name] for name, *_ in CLASSES)).replace('@MAKE@', ','.join(makers))
    (directory/'identityprobe.ts').write_text(code)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.IdentityProbe identityprobe.ts\n')
    return ('import probes.IdentityProbe;\nimport com.badlogic.gdx.net.HttpParametersUtils;\n',
            f'import {{IdentityProbe}} from "./identityprobe.ts";\nimport {{HttpParametersUtils}} from "{module}records.c";\n')
