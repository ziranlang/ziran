"""DataInput, DataOutput, CRC, UBJSON, PropertiesUtils and the exception types."""
import struct
from pathlib import Path

from service_cases import lit, simple, ts as service_ts

ROOT = Path(__file__).resolve().parents[3]
U = 'com.badlogic.gdx.utils.'
DIN, DOUT, DBUF, CRC = U + 'DataInput', U + 'DataOutput', U + 'DataBuffer', U + 'compression.CRC'
READER, WRITER, PROPS = U + 'UBJsonReader', U + 'UBJsonWriter', U + 'PropertiesUtils'
GDX, SERIAL, REFLECT = U + 'GdxRuntimeException', U + 'SerializationException', U + 'reflect.ReflectionException'
BASE = U + 'BaseJsonReader'
S, IN, OUT, FILE, WHY, VALUE = 'java.lang.String', 'java.io.InputStream', 'java.io.OutputStream', 'com.badlogic.gdx.files.FileHandle', 'java.lang.Throwable', U + 'JsonValue'
TEXTS = ('', 'a', 'plain text', 'aé', 'éa', '€', '😀', 'mixed é€ end')


def attempt(body, before='var t=new DataProbe(); '):
    return before + 'try { ' + body + ' } catch(Exception e) { return t.log+DataProbe.kind(e); } finally { t.done(); }'


def data_cases():
    numbers = (0, 1, 63, 64, 127, 128, 16383, 16384, 2097151, 2097152, 268435455, 268435456, 2147483647, -1, -64, -65, -8192, -8193, -2147483648)
    for value in numbers:
        for positive in ('true', 'false'):
            yield DOUT, 'writeInt(int,boolean)', attempt(f'var b=new DataBuffer(); var n=b.writeInt({value},{positive}); return DataProbe.hex(b.toArray())+n;')
            yield DIN, 'readInt(boolean)', attempt(f'var b=new DataBuffer(); b.writeInt({value},{positive}); var r=new DataInput(t.bytes(b.toArray())); return r.readInt({positive})+","+r.available();')
    for text in TEXTS:
        yield DOUT, f'writeString({S})', attempt(f'var b=new DataBuffer(); b.writeString({lit(text)}); return DataProbe.hex(b.toArray())+b.size();')
        yield DIN, 'readString()', attempt(f'var b=new DataBuffer(); b.writeString({lit(text)}); b.writeByte(7); var r=new DataInput(t.bytes(b.toArray())); return r.readString()+r.readByte();')
    yield DOUT, f'writeString({S})', attempt('var b=new DataBuffer(); b.writeString(null); return DataProbe.hex(b.toArray());')
    yield DOUT, f'writeString({S})', attempt('var b=new DataBuffer(); b.writeString(DataProbe.repeat("ab",100)); b.writeString(DataProbe.repeat("é",70)); var r=new DataInput(t.bytes(b.toArray())); var a=r.readString(); var c=r.readString(); return DataProbe.same(a,DataProbe.repeat("ab",100))+","+DataProbe.same(c,DataProbe.repeat("é",70))+b.size();')
    for doc in ('00', '01', '02', '0341', '02c3', '0380', '04f0419f41', 'ffffffff0f', '80808080', ''):
        yield DIN, 'readString()', attempt(f'return "="+DataProbe.units(new DataInput(t.hex("{doc}")).readString());')
        yield DIN, 'readInt(boolean)', attempt(f'return new DataInput(t.hex("{doc}")).readInt(true);')
    for method, docs in {'readShort()': ('0102', 'ff80', '01'), 'readUnsignedShort()': ('ff80', '01'), 'readInt()': ('01020304', '80000000', '010203'), 'readLong()': ('0000060504030201', 'fffffffffffffffe', '01'), 'readFloat()': (struct.pack('>f', 2.5).hex(), '01'), 'readDouble()': (struct.pack('>d', -0.1).hex(), '01'), 'readBoolean()': ('02', ''), 'readUTF()': ('00026162', '0003e282ac', '0001c3'), 'readLine()': ('610d0a62', '')}.items():
        for doc in docs:
            yield DIN, f'<init>({IN})', attempt(f'return new DataInput(t.hex("{doc}")).{method};')
    for call in ('write(300)', 'write(new byte[]{1,-2,3})', 'write(new byte[]{1,-2,3},1,2)', 'writeByte(-200)', 'writeBoolean(true)', 'writeShort(-2)', 'writeShort(70000)', 'writeInt(-2)', 'writeLong(-2L)', 'writeLong(1099511627776L)', 'writeLong(9007199254740991L)', 'writeFloat(0.1f)', 'writeDouble(-0.1)', 'writeChars("aé€")', 'writeBytes("aé")', 'writeUTF("aé€")'):
        yield DOUT, f'<init>({OUT})', attempt(f'var o=t.sink(); var d=new DataOutput(o); d.{call}; d.flush(); return t.sent(o)+d.size();')
    for make in ('', '0', '3'):
        kind = '<init>(int)' if make else '<init>()'
        yield DBUF, kind, attempt(f'var b=new DataBuffer({make}); return b.getBuffer().length+","+b.toArray().length;')
        for write in ('', 'b.writeInt(5); ', 'b.writeString("hello"); b.writeInt(1); '):
            yield DBUF, 'getBuffer()', attempt(f'var b=new DataBuffer({make}); {write}return DataProbe.hex(b.getBuffer());')
            yield DBUF, 'toArray()', attempt(f'var b=new DataBuffer({make}); {write}return DataProbe.hex(b.toArray());')
    yield DBUF, '<init>(int)', attempt('return new DataBuffer(-1).size();')


def crc_cases():
    new = 'var c=new CRC(); '
    data = 'new byte[]{49,50,51,52,53,54,55,56,57}'
    yield CRC, '<init>()', attempt(new + 'return c.GetDigest();')
    yield CRC, 'GetDigest()', attempt(new + f'c.Update({data}); var a=c.GetDigest(); return a+","+c.GetDigest();')
    for part in (data, 'new byte[]{0}', 'new byte[]{-1,-128,127}'):
        yield CRC, 'Update(byte[])', attempt(new + f'c.Update({part}); return c.GetDigest();')
    for part in ('0,9', '2,3', '0,0', '9,0', '3,-1'):
        yield CRC, 'Update(byte[],int,int)', attempt(new + f'c.Update({data},{part}); return c.GetDigest();')
    for value in (0, 1, 255, 256, -1, 77777):
        yield CRC, 'UpdateByte(int)', attempt(new + f'c.UpdateByte({value}); c.UpdateByte(5); return c.GetDigest();')
    yield CRC, 'Init()', attempt(new + f'c.Update({data}); c.Init(); return c.GetDigest();')
    for i in (0, 1, 8, 128, 255):
        yield CRC, 'Table', f'return CRC.Table[{i}]+","+CRC.Table.length;'


def h(text):
    return text.encode().hex()


DOCS = [h('Z'), h('T'), h('F'), h('B') + 'ff', h('U') + '80', h('i') + 'ff80', h('I') + 'ffff0001', h('l') + '80000000', h('L') + '0000000100000000', h('d') + struct.pack('>f', 2).hex(), h('d') + struct.pack('>f', 0.1).hex(), h('D') + struct.pack('>d', 1e300).hex(),
        h('Si') + '03' + h('abc'), h('SI') + '0002' + h('ab'), h('Sl') + '00000001' + h('a'), h('SL') + '0000000000000001' + h('a'), h('S') + '00000002' + h('ab'), h('s') + '02' + h('ab'), h('Si') + '00', h('Si') + '05' + h('ab'), h('C') + '20ac',
        h('[]'), h('[ZTF]'), h('[Z'), h('['), h('[$U#i') + '03010203', h('[#i') + '02' + h('ZT'), h('[#i') + '00', h('[#Z'), h('[$i#i') + '02000a000b', h('[[Z][T]]'), h('[TT'),
        h('{}'), h('{i') + '01' + h('aZ}'), h('{i') + '01' + h('aTi') + '02' + h('bbSi') + '01' + h('x}'), h('{$U#i') + '02' + h('i') + '01' + h('a') + '01' + h('i') + '01' + h('b') + '02', h('{#i') + '01' + h('i') + '01' + h('aZ'), h('{#i') + '00', h('{Q'), h('{s') + '01' + h('aZ}'), h('{'),
        h('aU') + '020102', h('AU') + '00000003010203', h('aB') + '00', h('aU') + '0201', h('Q'), '', h('D') + '00', h('{i') + '01' + h('a[i') + '0001' + h('{i') + '01' + h('bT}]}')]


def reader_cases():
    for doc in DOCS:
        for old in ('', 'r.oldFormat=false; '):
            yield READER, f'parse({IN})', attempt(f'var r=new UBJsonReader(); {old}return DataProbe.tree(r.parse(t.hex("{doc}")))+t.log;')
        yield READER, 'parse(java.io.DataInputStream)', attempt(f'return DataProbe.tree(new UBJsonReader().parse(new DataInput(t.hex("{doc}"))))+t.log;')
    for doc in (DOCS[33], DOCS[-1], '', h('Q')):
        for of in (READER, BASE):
            yield of, f'parse({FILE})', attempt(f'return DataProbe.tree(new UBJsonReader().parse(t.file("{doc}")));')
    yield READER, f'parse({FILE})', attempt('return DataProbe.tree(new UBJsonReader().parse(t.gone()));')
    yield READER, 'oldFormat', 'return new UBJsonReader().oldFormat;'
    yield READER, '<init>()', attempt(f'return DataProbe.tree(new UBJsonReader().parse(t.hex("{h("Z")}")));')


INTS = ('0', '5', '-1', '2147483647', '-2147483648')
SIMPLE = [('int', v) for v in INTS] + [('long', '4294967296L'), ('long', '-9007199254740991L'), ('float', '1.5f'), ('float', '-0.25f'), ('double', '0.1'), ('double', '1e300'), ('boolean', 'true'), ('boolean', 'false')] + [(S, lit(text)) for text in TEXTS]
LISTS = [('int[]', 'new int[]{1,-2,300000}'), ('int[]', 'new int[]{}'), ('long[]', 'new long[]{4294967296L,1L}'), ('float[]', 'new float[]{1.5f,2f}'), ('double[]', 'new double[]{0.1,2.0}'), ('boolean[]', 'new boolean[]{true,false}'), (S + '[]', 'new String[]{"a","é",""}')]


def writer_cases():
    new = 'var o=t.sink(); var w=new UBJsonWriter(o); '
    end = 'return t.sent(o)+t.log;'
    for kind, low, high in [('byte', -128, 127), ('short', -32768, 32767), ('char', 0, 65535)]:
        for suffix, value in [('', f'({kind}){low}'), ('', f'({kind}){high}'),
                              ('[]', f'new {kind}[]{{{low},42,{high}}}'), ('[]', f'new {kind}[]{{}}')]:
            typed = new + f'var narrow={value}; '
            yield WRITER, f'value({kind}{suffix})', attempt(typed + f'w.array().value(narrow).value(narrow).pop(); {end}')
            yield WRITER, f'set({S},{kind}{suffix})', attempt(typed + f'w.object().set("k",narrow).pop(); {end}')
    for kind, value in (*SIMPLE, *LISTS):
        yield WRITER, f'value({kind})', attempt(new + f'w.value({value}); {end}')
        yield WRITER, f'set({S},{kind})', attempt(new + f'w.object().set("k",{value}).pop(); {end}')
        yield WRITER, f'value({kind})', attempt(new + f'w.array().value({value}).value({value}).pop(); {end}')
    for text in TEXTS:
        yield WRITER, f'name({S})', attempt(new + f'w.object().name({lit(text)}).value().pop(); {end}')
    for size in (127, 128, 32767, 32768):
        yield WRITER, f'value({S})', attempt(new + f'w.value(DataProbe.repeat("a",{size})); return t.sent(o).substring(0,24);')
        yield WRITER, f'name({S})', attempt(new + f'w.object(); w.name(DataProbe.repeat("a",{size})); return t.sent(o).substring(0,24);')
    yield WRITER, 'value()', attempt(new + f'w.value(); {end}')
    yield WRITER, f'set({S})', attempt(new + f'w.object().set("a").pop(); {end}')
    for start, open_ in (('object', 'o'), ('array', 'a')):
        yield WRITER, f'{start}()', attempt(new + f'w.{start}(); w.{start}(); {end}')
        yield WRITER, f'{start}()', attempt(new + f'w.{start}().pop(); {end}')
        yield WRITER, f'{start}({S})', attempt(new + f'w.object().{start}("n").pop().pop(); {end}')
        yield WRITER, f'{start}({S})', attempt(new + f'w.{start}("n"); {end}')
        yield WRITER, f'{start}({S})', attempt(new + f'w.array().{start}("n"); {end}')
    for body in ('w.pop();', 'w.object().pop().pop();', 'w.object().name("a").pop();'):
        yield WRITER, 'pop()', attempt(new + f'{body} {end}')
    for body in ('w.name("a");', 'w.array().name("a");', 'w.object().value(5);', 'w.object().value("a");'):
        yield WRITER, f'name({S})', attempt(new + f'{body} {end}')
    yield WRITER, 'flush()', attempt(new + f'w.array(); w.flush(); {end}')
    yield WRITER, 'close()', attempt(new + f'w.object().array("a").value(true); w.close(); {end}')
    yield WRITER, 'close()', attempt(new + f'w.object().name("a"); w.close(); {end}')
    yield WRITER, f'<init>({OUT})', attempt('var o=t.sink(); var d=new DataOutput(o); var w=new UBJsonWriter(d); w.value(5); return t.sent(o)+d.size();')
    for doc in ('{"a":1,"b":[1.5,true,null,"x"],"c":{}}', '[1,[2,{"d":false}]]', '5', '2.5', '"text"', 'true', 'null', '9007199254740991'):
        yield WRITER, f'value({VALUE})', attempt(new + f'w.value(new JsonReader().parse({lit(doc)})); {end}')
        yield WRITER, f'value({VALUE})', attempt(new + f'w.value(new JsonReader().parse({lit(doc)})); w.close(); var r=new UBJsonReader(); r.oldFormat=false; return DataProbe.tree(r.parse(t.bytes(o.toByteArray())));')
    yield WRITER, f'value({VALUE})', attempt(new + f'w.object(); w.value(new JsonReader().parse("{{a:7}}").get("a")); {end}')
    yield WRITER, 'value(java.lang.Object)', attempt(new + f'Object v="s"; w.value(v); Object n=0.1; w.value(n); Object i=7; w.value(i); {end}')
    yield WRITER, 'value(java.lang.Object)', attempt(new + f'Object v=t; w.value(v); {end}')


PROPERTIES = ['', 'a=1', 'a=1\n', 'a : 1\nb 2\nc\n', '  a = b c \n', '# note\n! other\na=1', '#only', 'a=\\\n  1\\\r\n  2', 'a\\ b=c', 'a\\=b=c\\:d', 'k=\\u0041\\u00e9', 'k=\\u00', 'k=\\u00zz', 'a=\\t\\n\\r\\f\\b\\q', 'a=1\r\nb=2\rc=3', '=v', 'a=b=c', 'a=1\\', '\n\n', 'a\tb', 'a  =  b', 'a#b=#c', 'k=\\\\', 'a=1\na=2', 'a \\\n b', 'é=😀']


def properties_cases():
    for text in PROPERTIES:
        yield PROPS, f'load({U}ObjectMap,java.io.Reader)', attempt(f'var m=new ObjectMap(); PropertiesUtils.load(m,t.reader({lit(text)})); return DataProbe.map(m);')
    yield PROPS, f'load({U}ObjectMap,java.io.Reader)', attempt('PropertiesUtils.load(null,t.reader("")); return "";')
    yield PROPS, f'load({U}ObjectMap,java.io.Reader)', attempt('PropertiesUtils.load(new ObjectMap(),null); return "";')
    store = f'store({U}ObjectMap,java.io.Writer,{S})'
    for key, value in (('a', '1'), (' a b ', ' c d '), ('=:#!', '=:#!'), ('\n\r\t\f\\', '\n\r\t\f\\'), ('é😀', '€'), ('', '')):
        yield PROPS, store, attempt(f'var m=new ObjectMap(); m.put({lit(key)},{lit(value)}); var w=t.writer(); PropertiesUtils.store(m,w,null); return DataProbe.dated(w.toString());')
        yield PROPS, store, attempt(f'var m=new ObjectMap(); m.put({lit(key)},{lit(value)}); var w=t.writer(); PropertiesUtils.store(m,w,"c"); var n=new ObjectMap(); PropertiesUtils.load(n,t.reader(w.toString())); return DataProbe.map(n);')
    for comment in ('', 'note', 'two\nlines', 'a\r\nb', 'a\rb\n', 'a\n#b\n!c', 'é€ÿĀ', '\n'):
        yield PROPS, store, attempt(f'var w=t.writer(); PropertiesUtils.store(new ObjectMap(),w,{lit(comment)}); return DataProbe.dated(w.toString());')


def exception_cases():
    show = 'return DataProbe.show(e);'
    causes = ('null', 'new GdxRuntimeException("inner")', 'new SerializationException("inner",new ReflectionException("deep"))')
    for owner in (GDX, SERIAL, REFLECT):
        name = simple(owner)
        for text in ('"m"', '""'):
            yield owner, f'<init>({S})', f'var e=new {name}({text}); {show}'
            for cause in causes:
                yield owner, f'<init>({S},{WHY})', f'var e=new {name}({text},{cause}); {show}'
        for cause in causes[1:]:
            yield owner, f'<init>({WHY})', f'var c={cause}; var e=new {name}(c); return DataProbe.show(e)+(e.getCause()==c);'
        if owner != GDX:
            yield owner, '<init>()', f'var e=new {name}(); {show}'
    chain = 'var e=new SerializationException("a",new GdxRuntimeException("b",new ReflectionException("c"))); '
    for name in ('GdxRuntimeException', 'ReflectionException', 'SerializationException'):
        yield SERIAL, 'causedBy(java.lang.Class)', chain + f'return e.causedBy({name}.class);'
        yield SERIAL, 'causedBy(java.lang.Class)', f'return new SerializationException("a").causedBy({name}.class);'
    for new in ('"m"', '""', ''):
        yield SERIAL, f'addTrace({S})', f'var e=new SerializationException({new}); e.addTrace("one"); e.addTrace("two"); return DataProbe.show(e);'
        yield SERIAL, 'getMessage()', f'return new SerializationException({new}).getMessage()+"";'
    yield SERIAL, f'addTrace({S})', attempt('new SerializationException("m").addTrace(null); return "added";')


def fixtures():
    yield from data_cases()
    yield from crc_cases()
    yield from reader_cases()
    yield from writer_cases()
    yield from properties_cases()
    yield from exception_cases()


CHECKS = {DIN: 'new DataInput(null)', DOUT: 'new DataOutput(null)', DBUF: 'new DataBuffer()', CRC: 'new CRC()', READER: 'new UBJsonReader()', WRITER: 'new UBJsonWriter(null)', GDX: 'new GdxRuntimeException("")', SERIAL: 'new SerializationException()', REFLECT: 'new ReflectionException()'}


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'dataCase{i}()'


def type_checks():
    for owner in CHECKS:
        yield owner, '@type', f'data{simple(owner)}Type()'
    yield PROPS, '@type', 'dataPropertiesType()'


def ts(body):
    import re
    for kind in ('byte', 'short', 'char'):
        if f'var narrow=({kind})' in body or f'var narrow=new {kind}[]' in body:
            body = body.replace(f'({kind})', '').replace('.value(narrow)', f'.value{kind.title()}(narrow)')
            body = body.replace('.set("k",narrow)', f'.set{kind.title()}("k",narrow)')
    body = re.sub(r'new (?:byte|short|char|int|long|float|double|boolean|String)\[\]\{([^}]*)\}', r'[\1]', body)
    body = re.sub(r'(\w+)\.class\b', r'\1', body).replace('Object v=', 'var v=').replace('Object n=', 'var n=').replace('Object i=', 'var i=')
    return service_ts(body)


def helpers(language):
    java = language == 'java'
    if java:
        yield 'static Object dataPropertiesType() { return ClassReflection.getSimpleName(PropertiesUtils.class); }\n'
    else:
        yield 'function dataPropertiesType() { return ClassReflection.getSimpleName(PropertiesUtils); }\n'
    for owner, value in CHECKS.items():
        name = simple(owner)
        if java:
            yield f'static Object data{name}Type() {{ Object wide={value}; Object other=new Rectangle(); return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function data{name}Type() {{ const wide:unknown={value}; return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},new Rectangle()); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object dataCase{i}() {{ {body} }}\n' if java else f'function dataCase{i}():any {{ {ts(body)} }}\n'


JAVA = r'''package probes;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.utils.*;
import com.badlogic.gdx.utils.reflect.ReflectionException;
import java.io.*;
import java.util.ArrayList;
import java.util.Collections;
public class DataProbe {
    public String log = "";
    private FileHandle file;
    public static String kind(Exception e) {
        boolean told = e instanceof GdxRuntimeException || e instanceof SerializationException || e instanceof IllegalStateException || e instanceof IllegalArgumentException;
        return "!" + e.getClass().getSimpleName() + (told ? ":" + String.valueOf(e.getMessage()).replaceAll("/tmp/[^ ]*", "FILE") : "") + (e instanceof SerializationException && e.getCause() != null ? "<" + e.getCause().getClass().getSimpleName() : "");
    }
    public static String show(Exception e) {
        Throwable cause = e.getCause();
        return clean(e.getClass().getSimpleName() + "|" + e.getMessage() + "|" + e + "|" + (cause == null ? "none" : cause.getMessage()));
    }
    static String clean(String text) { return text.replace("\n", "|").replace("\r", "~").replace("\t", "^").replace("\f", "%").replace("\b", "@").replace("\0", "0"); }
    public void done() { if (file != null) file.delete(); }
    public FileHandle file(String text) { file = FileHandle.tempFile("gdxprobe"); file.writeBytes(parse(text), false); return file; }
    public FileHandle gone() { file("").delete(); return file; }
    public InputStream bytes(byte[] data) { return new ByteArrayInputStream(data) { public void close() { log += "close;"; } }; }
    static byte[] parse(String text) {
        byte[] data = new byte[text.length() / 2];
        for (int i = 0; i < data.length; i++) data[i] = (byte)Integer.parseInt(text.substring(i * 2, i * 2 + 2), 16);
        return data;
    }
    public InputStream hex(String text) { return bytes(parse(text)); }
    public static String hex(byte[] data) { StringBuilder text = new StringBuilder(); for (byte value : data) text.append(String.format("%02x", value)); return text + ":"; }
    public ByteArrayOutputStream sink() { return new ByteArrayOutputStream() { public void close() { log += "close;"; } public void flush() { log += "flush;"; } }; }
    public String sent(ByteArrayOutputStream sink) { return hex(sink.toByteArray()); }
    public static String repeat(String text, int count) { return text.repeat(count); }
    public static boolean same(String a, String b) { return a.equals(b); }
    public static String units(String text) { if (text == null) return "null"; String out = ""; for (char unit : text.toCharArray()) out += (int)unit + ","; return out; }
    public static String tree(JsonValue value) {
        String text = value.type() + (value.name == null ? "" : "'" + value.name + "'");
        if (value.isObject() || value.isArray()) {
            text += value.size + "(";
            for (JsonValue child = value.child; child != null; child = child.next) text += tree(child) + (child.parent == value) + (child.prev != null) + ";";
            return text + ")" + (value.last != null);
        }
        if (value.isNull()) return text;
        if (value.isString()) return text + value.asString();
        if (value.isDouble()) return text + (value.asDouble() * 8) % 1000 + (value.asDouble() == 0.1) + (value.asDouble() == 0.1f) + (value.asDouble() == 1e300);
        return text + value.asLong();
    }
    public static String map(ObjectMap<String, String> map) {
        ArrayList<String> out = new ArrayList<>();
        for (ObjectMap.Entry<String, String> entry : map) out.add(clean(entry.key) + "=" + clean(entry.value));
        Collections.sort(out);
        return map.size + ":" + String.join(";", out);
    }
    public Reader reader(String text) { return new StringReader(text); }
    public Writer writer() { return new StringWriter(); }
    public static String dated(String text) {
        String[] lines = text.split("\n", -1);
        for (int i = 0; i < lines.length; i++) if (lines[i].matches("#[A-Z][a-z]{2} [A-Z][a-z]{2} \\d\\d \\d\\d:\\d\\d:\\d\\d \\S+ \\d{4}")) lines[i] = "DATE";
        return clean(String.join("\n", lines));
    }
}
'''

TS = r'''
export class DataProbe {
    log = "";
    handle:any = null;
    static kind(e:any):string {
        const told=["GdxRuntimeException","SerializationException","IllegalStateException","IllegalArgumentException"].indexOf(e.name)>=0;
        let text=told ? ":"+e.message : "";
        const at=text.indexOf("/tmp/");
        if(at>=0) { const end=text.indexOf(" ",at); text=text.slice(0,at)+"FILE"+(end<0 ? "" : text.slice(end)); }
        return "!"+e.name+text+(e.name==="SerializationException" && e.cause ? "<"+e.cause.name : "");
    }
    static show(e:any):string { const cause=e.getCause(); return DataProbe.clean(e.name+"|"+e.getMessage()+"|"+e.toString()+"|"+(cause===null ? "none" : cause.getMessage())); }
    static clean(text:string):string {
        for(const [from,to] of [["\n","|"],["\r","~"],["\t","^"],["\f","%"],["\b","@"],["\0","0"]]) text=text.split(from).join(to);
        return text;
    }
    done():void { if(this.handle!==null) this.handle.delete(); }
    file(text:string):any { this.handle=FileHandle.tempFile("gdxprobe"); this.handle.writeBytes(DataProbe.parse(text),false); return this.handle; }
    gone():any { this.file("").delete(); return this.handle; }
    static parse(text:string):number[] { const data:number[]=[]; for(let i=0;i<text.length;i+=2) { const byte=parseInt(text.slice(i,i+2),16); data.push(byte>127 ? byte-256 : byte); } return data; }
    bytes(data:any):any {
        const probe=this;
        let at=0;
        return {
            available(){ return data.length-at; }, close(){ probe.log+="close;"; },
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
    hex(text:string):any { return this.bytes(DataProbe.parse(text)); }
    static hex(data:any):string { let text=""; for(let i=0;i<data.length;i++) { const byte=(data[i]&255).toString(16); text+=byte.length<2 ? "0"+byte : byte; } return text+":"; }
    sink():any {
        const held:number[]=[], probe=this;
        return {toByteArray(){ return held; }, close(){ probe.log+="close;"; }, flush(){ probe.log+="flush;"; }, write(data:any,offset:number,count:number){ for(let i=0;i<count;i++) held.push(data[offset+i]); }};
    }
    sent(sink:any):string { return DataProbe.hex(sink.toByteArray()); }
    static repeat(text:string,count:number):string { return text.repeat(count); }
    static same(a:string,b:string):boolean { return a===b; }
    static units(text:string|null):string { if(text===null) return "null"; let out=""; for(let i=0;i<text.length;i++) out+=text.charCodeAt(i)+","; return out; }
    static tree(value:any):string {
        let text=value.type()+(value.name===null ? "" : "'"+value.name+"'");
        if(value.isObject() || value.isArray()) {
            text+=value.size+"(";
            for(let child=value.child;child!==null;child=child.next) text+=DataProbe.tree(child)+(child.parent===value)+(child.prev!==null)+";";
            return text+")"+(value.last!==null);
        }
        if(value.isNull()) return text;
        if(value.isString()) return text+value.asString();
        const real=value.isDouble() ? value.asDouble() : 0, part=(real*8)%1000;
        if(value.isDouble()) return text+(part===Math.trunc(part) ? part+".0" : part)+(real===0.1)+(real===Math.fround(0.1))+(real===1e300);
        return text+value.asLong();
    }
    static map(map:any):string {
        const out:string[]=[], entries=map.entries();
        while(entries.hasNext()) { const entry=entries.next(); out.push(DataProbe.clean(entry.key)+"="+DataProbe.clean(entry.value)); }
        return map.size+":"+out.sort().join(";");
    }
    reader(text:string):any { let at=0; return {read(){ return at<text.length ? text.charCodeAt(at++) : -1; }}; }
    writer():any { let held=""; return {write(text:string){ held+=text; }, flush(){}, toString(){ return held; }}; }
    static dated(text:string):string {
        return DataProbe.clean(text.split("\n").map(line=>/^#[A-Z][a-z]{2} [A-Z][a-z]{2} \d\d \d\d:\d\d:\d\d \S+ \d{4}$/.test(line) ? "DATE" : line).join("\n"));
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/DataProbe.java').write_text(JAVA)
    module = f'{ROOT}/modules/gdx/'
    (directory/'dataprobe.ts').write_text(f'import {{FileHandle}} from "{module}files.c";\n' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.DataProbe dataprobe.ts\n')
    names = {'contracts.c': (DIN, DOUT, DBUF, CRC, GDX, SERIAL, REFLECT), 'records.c': (READER, WRITER, PROPS)}
    java = 'import probes.DataProbe;\n' + ''.join(f'import {owner};\n' for group in names.values() for owner in group)
    return java, 'import {DataProbe} from "./dataprobe.ts";\n' + ''.join(f'import {{{", ".join(map(simple, group))}}} from "{module}{file}";\n' for file, group in names.items())
