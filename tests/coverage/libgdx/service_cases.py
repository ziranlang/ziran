"""Game and screens, file resolvers, preferences, StreamUtils and LittleEndianInputStream."""
import json
import re
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.'
GAME, SCREEN, SCREENS, PREFS, APP = G + 'Game', G + 'Screen', G + 'ScreenAdapter', G + 'Preferences', G + 'Application'
LOADERS = G + 'assets.loaders.'
RESOLVER, KINDS = LOADERS + 'FileHandleResolver', LOADERS + 'resolvers.'
PREFIX, SIZES = KINDS + 'PrefixFileHandleResolver', KINDS + 'ResolutionFileResolver'
SIZE = SIZES + '$Resolution'
STREAMS, LITTLE = G + 'utils.StreamUtils', G + 'utils.LittleEndianInputStream'
BUFFER = STREAMS + '$OptimizedByteArrayOutputStream'
S, IN, OUT = 'java.lang.String', 'java.io.InputStream', 'java.io.OutputStream'


def lit(text):
    return json.dumps(text)


def attempt(body, before='var t=new ServiceProbe(); '):
    return before + 'try { ' + body + ' } catch(Exception e) { return t.log+ServiceProbe.kind(e); } finally { t.done(); }'


def screen_cases():
    start = 'var g=t.game(); '
    calls = {'setScreen(' + SCREEN + ')': 'setScreen(t.screen("b"))', 'dispose()': 'dispose()', 'pause()': 'pause()', 'resume()': 'resume()', 'render()': 'render()', 'resize(int,int)': 'resize(7,9)'}
    for method, call in calls.items():
        for prepare in ('', 'g.setScreen(t.screen("a")); ', 'g.setScreen(t.screen("a")); g.setScreen(null); '):
            yield GAME, method, attempt(start + prepare + f'g.{call}; return t.log+(g.getScreen()==null);')
    yield GAME, 'getScreen()', attempt(start + 'var s=t.screen("a"); g.setScreen(s); return g.getScreen()==s;')
    yield GAME, '<init>()', attempt(start + 'g.create(); return t.log+(g.getScreen()==null);')
    for method, call in {'show()': 'show()', 'hide()': 'hide()', 'pause()': 'pause()', 'resume()': 'resume()', 'dispose()': 'dispose()', 'render(float)': 'render(0.5f)', 'resize(int,int)': 'resize(3,4)'}.items():
        yield SCREENS, method, attempt(f'var s=new ScreenAdapter(); s.{call}; var g=t.game(); g.setScreen(s); g.render(); return t.log+(g.getScreen()==s);')
    yield SCREENS, '<init>()', attempt('var g=t.game(); g.setScreen(new ScreenAdapter()); g.setScreen(null); return g.getScreen()==null;')


def resolver_cases():
    for kind in ('Classpath', 'Internal', 'External', 'Absolute', 'Local'):
        owner = f'{KINDS}{kind}FileHandleResolver'
        yield owner, '<init>()', attempt(f'var r=new {kind}FileHandleResolver(); return r.resolve("a").path();')
        for name in ('a/b.png', '/a//b/', '', '..'):
            for of in (owner, RESOLVER):
                yield of, f'resolve({S})', attempt(f'var f=new {kind}FileHandleResolver().resolve({lit(name)}); return f.path()+f.type().ordinal();')
    new = 'var r=new PrefixFileHandleResolver(t.resolver("b"),"p/"); '
    for name in ('a', '/a', ''):
        yield PREFIX, f'resolve({S})', attempt(new + f'return r.resolve({lit(name)}).path()+t.log;')
    yield PREFIX, f'<init>({RESOLVER},{S})', attempt(new + 'return r.getPrefix()+(r.getBaseResolver()!=null);')
    yield PREFIX, 'getPrefix()', attempt(new + 'return r.getPrefix();')
    yield PREFIX, f'setPrefix({S})', attempt(new + 'r.setPrefix("q-"); return r.getPrefix()+r.resolve("a").path();')
    yield PREFIX, 'getBaseResolver()', attempt(new + 'return r.getBaseResolver().resolve("z").path()+t.log;')
    yield PREFIX, f'setBaseResolver({RESOLVER})', attempt(new + 'r.setBaseResolver(t.resolver("c")); return r.resolve("a").path()+t.log;')
    yield PREFIX, f'resolve({S})', attempt('return new PrefixFileHandleResolver(null,"p").resolve("a").path();')
    sizes = ['new Resolution(320,480,"small")', 'new Resolution(480,800,"medium")', 'new Resolution(480,856,"tall")', 'new Resolution(1080,1920,"large")']
    screens = [(320, 480), (480, 320), (480, 800), (800, 480), (479, 900), (480, 856), (4000, 3000), (100, 100), (1080, 1920), (1920, 1080), (0, 0), (900, 860)]
    for order in (sizes, sizes[::-1], sizes[1:2], [sizes[3], sizes[0], sizes[2]]):
        listed = ','.join(order)
        for width, height in screens:
            yield SIZES, f'choose({SIZE}[])', attempt(f't.size({width},{height}); return ResolutionFileResolver.choose({listed}).folder;')
            yield SIZES, f'resolve({S})', attempt(f't.size({width},{height}); return new ResolutionFileResolver(t.resolver("m"),{listed}).resolve("d/a.png").path()+t.log;')
    for name in ('a.png', '/a.png', '/d/a.png', 'd/e/a.png', '', 'found'):
        yield SIZES, f'resolve({S})', attempt(f't.size(480,800); return new ResolutionFileResolver(t.resolver("m"),{sizes[1]}).resolve({lit(name)}).path()+t.log;')
    yield SIZES, f'<init>({RESOLVER},{SIZE}[])', attempt('return new ResolutionFileResolver(t.resolver("m"))==null;')
    yield SIZES, f'<init>({RESOLVER},{SIZE}[])', attempt(f't.size(480,800); return new ResolutionFileResolver(t.resolver("m"),{sizes[0]}).resolve("a").path();')


VALUES = {'Boolean': ['true', 'false'], 'Integer': ['0', '-7', '2147483647', '-2147483648'], 'Long': ['5L', '-9007199254740991L'], 'Float': ['1.5f', '0.1f', '-0.0f', '1e10f', '3f', '1e-5f'], 'String': ['"x"', '""', '"tRue"', '"12"', '" 12"', '"1.5"', '"é😀"', '"9999999999"']}
TYPED = {'Boolean': 'boolean', 'Integer': 'int', 'Long': 'long', 'Float': 'float', 'String': S}
DOCUMENTS = [
    '<properties><entry key="a">1</entry></properties>', '', '<x/>', '<!DOCTYPE properties SYSTEM "http://java.sun.com/dtd/properties.dtd"><properties/>',
]
HEAD = '<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE properties SYSTEM "http://java.sun.com/dtd/properties.dtd">\n<properties>'
DOCUMENTS += [HEAD + body + '</properties>' for body in (
    '', '<entry key="a">1</entry>', "<entry key='a'>1</entry>", '<comment>c</comment>\n<entry key="a">1</entry>\n<entry key="b">2</entry>\n', '<entry key="a">1</entry><entry key="a">2</entry>',
    '<entry key="a">x&amp;&lt;&gt;&quot;&apos;&#65;&#x42;&#x1f600;</entry>', '<entry key="a"><![CDATA[<x>&]]>y</entry>', '<entry key="a&amp;b">1</entry><entry key="a">\r\n x\ry </entry>', '<entry key="a"/>', '<entry key="a">&bad;</entry>', '<entry key="a">1',
)]


def preference_cases():
    new = 'var p=t.preferences(); '
    show = 'return ServiceProbe.show(p,"a","b");'
    for kind, values in VALUES.items():
        for value in values:
            yield PREFS, f'put{kind}({S},{TYPED[kind]})', attempt(new + f'p.put{kind}("a",{value}); return p.getString("a")+(p.put{kind}("b",{value})==p);')
            for read, sig in TYPED.items():
                text = 'p.getFloat("a")' if read == 'Float' else f'p.get{read}("a")'
                yield PREFS, f'get{read}({S})', attempt(new + f'p.put{kind}("a",{value}); return {text};')
    for read, sig, other in (('Boolean', 'boolean', 'true'), ('Integer', 'int', '-3'), ('Long', 'long', '9L'), ('Float', 'float', '2.5f'), ('String', S, '"else"')):
        yield PREFS, f'get{read}({S})', attempt(new + f'return p.get{read}("none");')
        yield PREFS, f'get{read}({S},{sig})', attempt(new + f'return p.get{read}("none",{other});')
        yield PREFS, f'get{read}({S},{sig})', attempt(new + f'p.putString("a","1"); return p.get{read}("a",{other});')
    yield PREFS, 'putString(' + S + ',' + S + ')', attempt(new + 'p.putString("a",null); return "stored";')
    yield PREFS, 'contains(' + S + ')', attempt(new + 'p.putString("a",""); return p.contains("a")+","+p.contains("b");')
    yield PREFS, 'remove(' + S + ')', attempt(new + 'p.putString("a","1"); p.putString("b","2"); p.remove("a"); p.remove("none"); ' + show)
    yield PREFS, 'clear()', attempt(new + 'p.putString("a","1"); p.clear(); ' + show)
    yield PREFS, 'get()', attempt(new + 'p.putString("a","1"); p.putFloat("b",2.5f); return ServiceProbe.map(p);')
    yield PREFS, 'get()', attempt(new + 'return ServiceProbe.map(p);')
    yield PREFS, 'put(java.util.Map)', attempt(new + 't.fill(p); return ServiceProbe.map(p);')
    for key, value in (('a', '1'), ('a&<>"\'', 'x&<>"\' y'), ('é😀', '😀é'), (' ', '  '), ('b', 'line\nnext\ttab'), ('a', '')):
        yield PREFS, 'flush()', attempt(new + f'p.putString({lit(key)},{lit(value)}); p.flush(); return t.written();')
        yield PREFS, 'flush()', attempt(new + f'p.putString({lit(key)},{lit(value)}); p.flush(); return ServiceProbe.map(t.preferences());')
    yield PREFS, 'flush()', attempt(new + 'p.flush(); p.putString("a","1"); return t.written()+ServiceProbe.map(t.preferences());')
    yield PREFS, 'flush()', attempt(new + 't.block(); p.flush(); return "written";')
    for text in DOCUMENTS:
        yield PREFS, 'get()', attempt(f't.write({lit(text)}); return ServiceProbe.map(t.preferences());')


def stream_cases():
    for size in (0, 1, 3, 4096, 5000):
        source = f't.bytes({size})'
        yield STREAMS, f'copyStream({IN},{OUT})', attempt(f'var o=t.sink(); StreamUtils.copyStream({source},o); return t.sum(o);')
        yield STREAMS, f'copyStreamToByteArray({IN})', attempt(f'return ServiceProbe.total(StreamUtils.copyStreamToByteArray({source}));')
        yield STREAMS, f'copyStreamToString({IN})', attempt(f'return ServiceProbe.size(StreamUtils.copyStreamToString({source}));')
        for buffer in (1, 7, 4096):
            yield STREAMS, f'copyStream({IN},{OUT},int)', attempt(f'var o=t.sink(); StreamUtils.copyStream({source},o,{buffer}); return t.sum(o)+t.log;')
            yield STREAMS, f'copyStream({IN},{OUT},byte[])', attempt(f'var o=t.sink(); StreamUtils.copyStream({source},o,new byte[{min(buffer, 9)}]); return t.sum(o);')
        for estimate in (-1, 0, 3, 9):
            yield STREAMS, f'copyStreamToByteArray({IN},int)', attempt(f'return ServiceProbe.total(StreamUtils.copyStreamToByteArray({source},{estimate}));')
            yield STREAMS, f'copyStreamToString({IN},int)', attempt(f'return ServiceProbe.size(StreamUtils.copyStreamToString({source},{estimate}));')
    for text in ('', 'plain', 'é😀'):
        for charset in ('"UTF-8"', '"ISO-8859-1"', '"UTF-16LE"', '"US-ASCII"', 'null', '"nope"'):
            yield STREAMS, f'copyStreamToString({IN},int,{S})', attempt(f'return StreamUtils.copyStreamToString(t.text({lit(text)}),4,{charset});')
        yield STREAMS, f'copyStreamToString({IN})', attempt(f'return StreamUtils.copyStreamToString(t.text({lit(text)}));')
    yield STREAMS, f'copyStream({IN},{OUT})', attempt('StreamUtils.copyStream(t.broken(),t.sink()); return "copied";')
    yield STREAMS, f'copyStream({IN},{OUT},int)', attempt('StreamUtils.copyStream(t.bytes(1),t.sink(),-1); return "copied";')
    yield STREAMS, 'closeQuietly(java.io.Closeable)', attempt('StreamUtils.closeQuietly(t.broken()); StreamUtils.closeQuietly(null); return t.log;')
    yield STREAMS, 'EMPTY_BYTES', 'return StreamUtils.EMPTY_BYTES.length;'
    yield STREAMS, '<init>()', 'return new StreamUtils()!=null;'
    for size in (0, 2, 5, -1):
        new = f'var b=new OptimizedByteArrayOutputStream({size}); '
        yield BUFFER, '<init>(int)', attempt(new + 'return b.size()+","+b.getBuffer().length;')
        for write in ('', 'b.write(65); ', 'b.write(65); b.write(300); ', 'b.write(new byte[]{1,2,3,4,5,6,-7},1,5); '):
            yield BUFFER, 'getBuffer()', attempt(new + write + 'return ServiceProbe.list(b.getBuffer())+b.size();')
            yield BUFFER, 'toByteArray()', attempt(new + write + 'return ServiceProbe.list(b.toByteArray())+(b.toByteArray()==b.getBuffer());')
    yield BUFFER, 'toByteArray()', attempt('var b=new OptimizedByteArrayOutputStream(2); b.write(65); b.write(66); b.reset(); b.write(67); return b.toString()+ServiceProbe.list(b.toByteArray());')


LITTLE_READS = {
    'readBoolean()': ['00', '01', 'ff', ''], 'readByte()': ['7f', '80', ''], 'readUnsignedByte()': ['7f', '80', ''],
    'readShort()': ['0102', 'ff80', 'ffff', '01', ''], 'readUnsignedShort()': ['0102', 'ff80', 'ffff', '01', ''], 'readChar()': ['0041', '4100', '20ac', '01', ''],
    'readInt()': ['01020304', 'ffffffff', '00000080', 'ffffff7f', '0102', ''], 'readLong()': ['0102030405060000', 'ffffffffffffffff', '0000000000e0ffff', 'feffffffffffffff', ''],
    'readFloat()': [struct.pack('<f', v).hex() for v in (1.5, -0.1, 1e30, 0.0)] + ['0000c07f', '0000807f', '01'],
    'readDouble()': [struct.pack('<d', v).hex() for v in (1.5, -0.1, 1e300, 5e-324)] + ['000000000000f87f', '000000000000f0ff', '01'],
    'readLine()': ['', '6162', '61620a6364', '61620d0a6364', '61620d6364', '0a', '0d', 'e90a'],
    'readUTF()': ['0000', '00026162', '0002c3a9', '0003e282ac', '0002c080', '0006eda0bdedb880', '0002c341', '0001c3', '000380e282', '0004f09f9880', '0002', '', '000361'],
}


def little_cases():
    for method, docs in LITTLE_READS.items():
        for doc in docs:
            add = '+0' if method == 'readChar()' else ''
            yield LITTLE, method, attempt(f'var r=new LittleEndianInputStream(t.hex("{doc}")); return r.{method}{add};')
    for doc in ('0102030405', '01', ''):
        new = f'var r=new LittleEndianInputStream(t.hex("{doc}")); var b=new byte[4]; '
        yield LITTLE, 'readFully(byte[])', attempt(new + 'r.readFully(b); return ServiceProbe.list(b)+r.available();')
        for part in ('0,0', '1,2', '3,1', '3,2', '-1,1', '0,-1'):
            yield LITTLE, 'readFully(byte[],int,int)', attempt(new + f'r.readFully(b,{part}); return ServiceProbe.list(b)+r.available();')
        for count in (0, 2, 9, -1):
            yield LITTLE, 'skipBytes(int)', attempt(new + f'return r.skipBytes({count})+","+r.available()+","+r.read();')
    for count, method in ((2, 'readShort()'), (4, 'readFloat()'), (8, 'readDouble()'), (3, 'readInt()')):
        yield LITTLE, method, attempt(f'var r=new LittleEndianInputStream(t.bytes({count + 3})); r.{method}; return r.available();')
    yield LITTLE, f'<init>({IN})', attempt('var r=new LittleEndianInputStream(t.hex("0102030405060708")); var a=r.readShort(); var b=r.readInt(); var c=r.readUnsignedShort(); r.close(); return a+","+b+","+c+t.log;')
    yield LITTLE, 'readLine()', attempt('var r=new LittleEndianInputStream(t.hex("610d620d0a63")); return r.readLine()+"|"+r.readLine()+"|"+r.readLine()+"|"+r.readLine();')
    yield LITTLE, 'readLine()', attempt('var r=new LittleEndianInputStream(t.hex("610d6263")); return r.readLine()+"|"+r.readByte()+"|"+r.readLine();')


def fixtures():
    yield from screen_cases()
    yield from resolver_cases()
    yield from preference_cases()
    yield from stream_cases()
    yield from little_cases()


CHECKS = {
    GAME: 'new ServiceProbe().game()', SCREENS: 'new ScreenAdapter()', PREFS: 'new ServiceProbe().preferences()', RESOLVER: 'new LocalFileHandleResolver()', PREFIX: 'new PrefixFileHandleResolver(null,"")',
    SIZES: 'new ResolutionFileResolver(null,new Resolution(1,1,""))', STREAMS: 'new StreamUtils()', LITTLE: 'new LittleEndianInputStream(null)', BUFFER: 'new OptimizedByteArrayOutputStream(1)',
    **{f'{KINDS}{kind}FileHandleResolver': f'new {kind}FileHandleResolver()' for kind in ('Classpath', 'Internal', 'External', 'Absolute', 'Local')},
}


def simple(owner):
    return owner.replace('$', '.').split('.')[-1]


def type_checks():
    for owner in CHECKS:
        yield owner, '@type', f'service{simple(owner)}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'serviceCase{i}()'


def ts(body):
    # Only code outside string literals changes.
    parts = re.split(r'("(?:[^"\\]|\\.)*")', body)
    for i in range(0, len(parts), 2):
        part = parts[i].replace('catch(Exception e)', 'catch(e:any)').replace('.length()', '.length')
        part = re.sub(r'new byte\[\]\{([^}]*)\}', r'[\1]', part)
        part = re.sub(r'new byte\[(\d+)\]', lambda m: '[' + ','.join(['0'] * int(m[1])) + ']', part)
        part = re.sub(r'(\d)[fL]\b', r'\1', part)
        parts[i] = re.sub(r'\bvar (\w+)=', r'let \1:any=', part)
    return ''.join(parts)


def helpers(language):
    java = language == 'java'
    for owner, value in CHECKS.items():
        name = simple(owner)
        if java:
            yield f'static Object service{name}Type() {{ Object wide={value}; Object other=new Rectangle(); return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function service{name}Type() {{ const wide:unknown={value}; return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},new Rectangle()); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        if java:
            yield f'static Object serviceCase{i}() {{ {body} }}\n'
        else:
            yield f'function serviceCase{i}():any {{ {ts(body)} }}\n'


JAVA = r'''package probes;
import com.badlogic.gdx.*;
import com.badlogic.gdx.assets.loaders.FileHandleResolver;
import com.badlogic.gdx.backends.headless.HeadlessPreferences;
import com.badlogic.gdx.files.*;
import com.badlogic.gdx.utils.GdxRuntimeException;
import java.io.*;
import java.lang.reflect.Proxy;
import java.nio.charset.StandardCharsets;
import java.util.*;
public class ServiceProbe {
    public String log = "";
    private int width = 640, height = 360;
    private Graphics held;
    private FileHandle file;
    public static String kind(Exception e) {
        boolean told = e instanceof GdxRuntimeException || e instanceof IllegalArgumentException && !(e instanceof NumberFormatException) || e instanceof NegativeArraySizeException;
        return "!" + e.getClass().getSimpleName() + (told ? ":" + e.getMessage().replaceAll("/tmp/[^ ]*", "FILE") : "");
    }
    private void hold() {
        if (held != null) return;
        held = Gdx.graphics;
        Gdx.graphics = (Graphics)Proxy.newProxyInstance(Graphics.class.getClassLoader(), new Class[] {Graphics.class}, (self, method, args) -> switch (method.getName()) {
            case "getWidth", "getBackBufferWidth" -> width;
            case "getHeight", "getBackBufferHeight" -> height;
            case "getDeltaTime" -> 0.25f;
            default -> null;
        });
    }
    public void size(int width, int height) { this.width = width; this.height = height; hold(); }
    public void done() {
        if (held != null) Gdx.graphics = held;
        held = null;
        if (file != null) { file.delete(); file.deleteDirectory(); }
    }
    public Game game() { hold(); return new Game() { public void create() {} }; }
    public Screen screen(String name) {
        return new Screen() {
            public void show() { log += name + "show;"; }
            public void hide() { log += name + "hide;"; }
            public void pause() { log += name + "pause;"; }
            public void resume() { log += name + "resume;"; }
            public void dispose() { log += name + "dispose;"; }
            public void render(float delta) { log += name + "render" + delta + ";"; }
            public void resize(int width, int height) { log += name + width + "x" + height + ";"; }
        };
    }
    public FileHandleResolver resolver(String name) {
        return new FileHandleResolver() { public FileHandle resolve(String path) {
            log += name + "(" + path + ");";
            return new FileHandle(path) { public boolean exists() { return path.contains("found") || path.contains("large"); } };
        } };
    }
    private FileHandle file() { if (file == null) { file = FileHandle.tempFile("gdxprobe"); file.delete(); } return file; }
    public Preferences preferences() { return new HeadlessPreferences(file()); }
    public void write(String text) {
        file().writeString(text, false);
        PrintStream shown = System.err;
        System.setErr(new PrintStream(OutputStream.nullOutputStream()));
        try { new HeadlessPreferences(file()); } finally { System.setErr(shown); }
        if (map(quiet()).equals("")) file().delete();
    }
    private Preferences quiet() {
        PrintStream shown = System.err;
        System.setErr(new PrintStream(OutputStream.nullOutputStream()));
        try { return new HeadlessPreferences(file()); } finally { System.setErr(shown); }
    }
    public void block() { file().mkdirs(); }
    public String written() { return clean(file().readString("UTF-8")); }
    static String clean(String text) { return text.replace("\n", "|").replace("\t", "~"); }
    public static String map(Preferences preferences) {
        ArrayList<String> out = new ArrayList<>();
        for (Map.Entry<String, ?> entry : preferences.get().entrySet()) out.add(clean(entry.getKey() + "=" + entry.getValue()));
        Collections.sort(out);
        return String.join(";", out);
    }
    public static String show(Preferences preferences, String a, String b) { return preferences.getString(a, "no") + preferences.getString(b, "no") + preferences.get().size(); }
    public void fill(Preferences preferences) {
        HashMap<String, Object> values = new HashMap<>();
        values.put("flag", true); values.put("whole", -12); values.put("real", 2.5f); values.put("text", "x"); values.put("wide", 5000000000L);
        preferences.put(values);
    }
    public InputStream bytes(int count) {
        byte[] data = new byte[count];
        for (int i = 0; i < count; i++) data[i] = (byte)(i * 7 % 120);
        return new ByteArrayInputStream(data);
    }
    public InputStream text(String text) { return new ByteArrayInputStream(text.getBytes(StandardCharsets.UTF_8)); }
    public InputStream hex(String text) {
        byte[] data = new byte[text.length() / 2];
        for (int i = 0; i < data.length; i++) data[i] = (byte)Integer.parseInt(text.substring(i * 2, i * 2 + 2), 16);
        return new ByteArrayInputStream(data) { public void close() { log += "close;"; } };
    }
    public ByteArrayOutputStream sink() { return new ByteArrayOutputStream(); }
    public String sum(ByteArrayOutputStream sink) { return total(sink.toByteArray()); }
    public static String total(byte[] data) { long sum = 0; for (int i = 0; i < data.length; i++) sum = (sum * 31 + data[i]) % 1000003; return data.length + ":" + sum; }
    public static String list(byte[] data) { String text = data.length + ":"; for (byte value : data) text += value + ","; return text; }
    public static int size(String text) { return text.length(); }
    public InputStream broken() {
        return new InputStream() {
            public int read() throws IOException { throw new IOException("gone"); }
            public void close() throws IOException { log += "close;"; throw new IOException("closed"); }
        };
    }
}
'''

TS = r'''
export class ServiceProbe {
    log = "";
    width = 640;
    height = 360;
    held:any = null;
    handle:any = null;
    static kind(e:any):string {
        const told=["GdxRuntimeException","IllegalArgumentException","NegativeArraySizeException"].indexOf(e.name)>=0;
        let text=told ? ":"+e.message : "";
        const at=text.indexOf("/tmp/");
        if(at>=0) { const end=text.indexOf(" ",at); text=text.slice(0,at)+"FILE"+(end<0 ? "" : text.slice(end)); }
        return "!"+e.name+text;
    }
    hold():void {
        if(this.held!==null) return;
        const services:any=Gdx, probe=this;
        this.held=services.graphics;
        services.graphics={getWidth:()=>probe.width, getBackBufferWidth:()=>probe.width, getHeight:()=>probe.height, getBackBufferHeight:()=>probe.height, getDeltaTime:()=>0.25};
    }
    size(width:number,height:number):void { this.width=width; this.height=height; this.hold(); }
    done():void {
        const services:any=Gdx;
        if(this.held!==null) services.graphics=this.held;
        this.held=null;
        if(this.handle!==null) { this.handle.delete(); this.handle.deleteDirectory(); }
    }
    game():any { this.hold(); return new Game(); }
    screen(name:string):any {
        const probe=this;
        return {
            show(){ probe.log+=name+"show;"; }, hide(){ probe.log+=name+"hide;"; }, pause(){ probe.log+=name+"pause;"; }, resume(){ probe.log+=name+"resume;"; },
            dispose(){ probe.log+=name+"dispose;"; }, render(delta:number){ probe.log+=name+"render"+delta+";"; }, resize(width:number,height:number){ probe.log+=name+width+"x"+height+";"; },
        };
    }
    resolver(name:string):any {
        const probe=this;
        return {resolve(path:string){
            probe.log+=name+"("+path+");";
            const file:any=new FileHandle(path);
            file.exists=()=>path.includes("found") || path.includes("large");
            return file;
        }};
    }
    file():any { if(this.handle===null) { this.handle=FileHandle.tempFile("gdxprobe"); this.handle.delete(); } return this.handle; }
    preferences():any { return new Preferences(this.file()); }
    write(text:string):void { this.file().writeString(text,false); }
    block():void { this.file().mkdirs(); }
    written():string { return ServiceProbe.clean(this.file().readString("UTF-8")); }
    static clean(text:string):string { return text.split("\n").join("|").split("\t").join("~"); }
    static map(preferences:any):string {
        const out:string[]=[];
        preferences.get().forEach((value:any,key:any)=>{ out.push(ServiceProbe.clean(key+"="+value)); });
        return out.sort().join(";");
    }
    static show(preferences:any,a:string,b:string):string { return preferences.getString(a,"no")+preferences.getString(b,"no")+preferences.get().size; }
    fill(preferences:any):void {
        const values=new Map<string,any>();
        values.set("flag",true); values.set("whole",-12); values.set("real",2.5); values.set("text","x"); values.set("wide",5000000000);
        preferences.put(values);
    }
    source(data:number[]):any {
        const probe=this;
        let at=0;
        return {
            chars:false, available(){ return data.length-at; }, close(){ probe.log+="close;"; },
            skip(count:number){ const step=Math.max(0,Math.min(count,data.length-at)); at+=step; return step; },
            read(into?:any,offset=0,length=-1){
                if(into===undefined) return at<data.length ? data[at++]&255 : -1;
                const size=length<0 ? into.length : length;
                if(at===data.length) return -1;
                let count=0;
                while(count<size && at<data.length) into[offset+count++]=data[at++];
                return count;
            },
        };
    }
    bytes(count:number):any { const data:number[]=[]; for(let i=0;i<count;i++) data.push(i*7%120); return this.source(data); }
    text(text:string):any { const data:number[]=[]; for(const byte of new TextEncoder().encode(text)) data.push(byte>127 ? byte-256 : byte); return this.source(data); }
    hex(text:string):any { const data:number[]=[]; for(let i=0;i<text.length;i+=2) { const byte=parseInt(text.slice(i,i+2),16); data.push(byte>127 ? byte-256 : byte); } return this.source(data); }
    sink():any { const held:number[]=[]; return {held, write(data:any,offset:number,count:number){ for(let i=0;i<count;i++) held.push(data[offset+i]); }}; }
    sum(sink:any):string { return ServiceProbe.total(sink.held); }
    static total(data:any):string { let sum=0; for(let i=0;i<data.length;i++) sum=(sum*31+data[i])%1000003; return data.length+":"+sum; }
    static list(data:any):string { let text=data.length+":"; for(let i=0;i<data.length;i++) text+=data[i]+","; return text; }
    static size(text:string):number { return text.length; }
    broken():any {
        const probe=this;
        const fail=(text:string)=>{ const e=new Error(text); e.name="IOException"; throw e; };
        return {read(){ fail("gone"); }, close(){ probe.log+="close;"; fail("closed"); }};
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/ServiceProbe.java').write_text(JAVA)
    module = f'{ROOT}/modules/gdx/'
    (directory/'serviceprobe.ts').write_text(f'import {{FileHandle, Preferences}} from "{module}files.c";\nimport {{Game, Gdx}} from "{module}game.c";\n' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ServiceProbe serviceprobe.ts\n')
    java = 'import probes.ServiceProbe;\n' + ''.join(f'import {owner.replace("$", ".")};\n' for owner in CHECKS if owner != STREAMS)
    # asset_cases already imports Resolution.
    game, contracts = [GAME, SCREENS], [LITTLE, BUFFER]
    files = [simple(owner) for owner in CHECKS if owner not in (*game, *contracts, STREAMS)]
    return java, (f'import {{ServiceProbe}} from "./serviceprobe.ts";\nimport {{Game, ScreenAdapter}} from "{module}game.c";\n'
                  f'import {{LittleEndianInputStream, OptimizedByteArrayOutputStream}} from "{module}contracts.c";\nimport {{{", ".join(files)}}} from "{module}files.c";\n')
