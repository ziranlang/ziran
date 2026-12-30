"""JsonReader, JsonSkimmer and JsonMatcher: documents, streams, events and captures."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
UTIL = 'com.badlogic.gdx.utils.'
READER, SKIMMER, MATCHER, BASE = (UTIL + name for name in ('JsonReader', 'JsonSkimmer', 'JsonMatcher', 'BaseJsonReader'))
TOKEN, PROCESSOR = SKIMMER + '$JsonToken', MATCHER + '$Processor'
VALUE = UTIL + 'JsonValue'
ITERATOR, SETTINGS = VALUE + '$JsonIterator', VALUE + '$PrettyPrintSettings'
OUTPUT = UTIL + 'JsonWriter$OutputType'
CHARS, STRING = 'char[],int,int', 'java.lang.String'
IO_READER, IO_STREAM, IO_WRITER = 'java.io.Reader', 'java.io.InputStream', 'java.io.Writer'

DOCS = [
    '', ' ', '5', '-5', '+5', '1.5', '1e3', '-1.5E-3', '1e', '1.2.3', '-', '1-2', '007', '0x10', '1f', 'NaN',
    '9223372036854775807', '9223372036854775808', '-9223372036854775808', '-9223372036854775809',
    '00000000000000000000012', '1e400', 'true', 'false', 'null', 'True', 'truey', '"true"', '"12"', '""', '"a b"',
    'plain text here  ', '\t spaced \t', '\ftext', '"é😀"', 'é😀',
    '[]', '{}', '[ ]', '{ }', '[1,2,3]', '[1 2]', '[1\n2\n3]', '[1,,2]', '[,1]', '[1,]', '[[],[[]],{}]', '[a b, c]',
    '{a:1}', '{"a":1}', '{a:1,b:2}', '{a:1\nb:2}', '{a:1,}', '{,a:1}', '{a:{b:{c:[1,{d:2}]}}}', '{a b:c d}', '{a:1,a:2}',
    '{ "a" : "b" , "c" : [ true , false , null ] }', '{"":1}', '{:1}', '{a:}', '{a}', '{a:b:c}', '{1:2}', '{a:http://x/y}',
    '// lead\n5', '/* lead */5', '5 // tail', '5 /* tail */', '[1,/*x*/2]', '[1,//x\n2]', '{a:/*x*/1}', '{/*x*/a:1}',
    '{a/*x*/:1}', '{a:1/*x*/}', '{a:1//x\n}', '[a/b, c/d]', '/* open', '// open', '[1] /* open', '/', '[1/',
    '"\\n\\t\\r\\b\\f\\/\\\\\\""', '"\\u0041\\u00e9"', '"\\ud83d\\ude00"', '"\\x"', '"\\u12"', '"\\u12g4"', '"\\u+041"', '"\\u-041"',
    'a\\tb', '{a\\tb:1}', '[a\\,b]', '"open', '"open\\', '"open\\"', '\\', 'a\\',
    '{', '[', '}', ']', '{a:1', '[1', '[1}', '{a:1]', '{a:[1}', '[[1]', '[1]]', '{}{}', '1,2', ':', ',', '{a:1}x', '[1]\n2',
    '\n\n[1,\n2}\n', '[1,2}' + 'x' * 80, ' ' * 40 + '[1}', '{a:"' + 'b' * 40 + '"]' + 'c' * 70,
]
STREAMS = ['', '5', '[1,2]', '{a:"é😀"}', '"open', '"open\\', '[1}', '{a:' + 'x' * 1010 + '}', '{a:' + 'x' * 1020 + '}', '[' + '1,' * 1100 + '2]']
EVENTS = [
    '', '5', 'null', '{a:1,b:"2",c:true,d:false,e:null}', '[1,[2],{a:[3]}]', '{"a\\tb":"c\\nd", e\\/f : g\\"h }', '["\\u0041b", plain  , "true", nullx]',
    '{a:1', '[1}', '["\\x"]', '["\\u12"]', '["\\u12z4"]', '["open\\', '["open', '{a:b/c, d:e//f\n}', '[true,null,false,tru,nulll]', '{a:/*x*/1}', '[,]',
    '["é😀"]',
]
PATTERNS = [
    # Names, captures and levels.
    '(a)', 'a/(b)', 'a/b/(c)', '(a,b)', '(a),(b)', 'a,b/(c)', '(*)', '*/(b)', '*/*/(c)', '**/(id)', '**/(id,name)', 'a/**/(id)',
    '(**)', '**', '(a', 'a)', 'a', '/', '(a)/', '/(a)', '(a)/(b)', '(a)(b)', "('a')", "('a b')", "('it''s')", "'x/y'/(z)", '(a b)',
    # Arrays, keys and processing.
    '(a[])', 'a[]', '(id[])', '**/(id[])', '*/(id[],name)', '(a[],b)', '(id)@', '(id@)', 'items/(id,name)@', 'items@/(id,name)',
    'items/*/(id)', 'items/*/(id,name)', 'items/*/(id,name)@', 'items/*@/(id,name)', 'items/*/(id@,name)', 'items/*/(id[])',
    'items/*/(id[],name[])', '**@/(id)', '**@/(id,name)', '**/(id)@', '**/(id@,name)', 'items@/*/(id[])', 'items/*/pos@/(x,y)', 'items/*/pos/(x,y)@',
    '(*)/x', '*/(*)', '*@/(*)', 'a@/(b)', '(a@[])', '(a[]@)', '(a@)/b', '**,a/(b)', '@', '()', '(,)', '(a,)', '*()', 'a/*()', 'items/*/*()', '*()@',
    '[]', '(a)[]', "('a)", "(''a)", "('a'b)", '(a@b)', '(a/b)', 'a//b', '(a)@@', '(a), (b)', ' (a)', '(a*)', '(***)', '**/**/(id)', '**/pos/(x)', '**/pos/**/(x)',
]
TREES = [
    '{a:1,b:2}', '{a:{b:{c:3},id:4},b:5}', '[1,[2,3],{a:4}]', '7',
    '{items:[{id:1,name:one,pos:{x:1,y:2}},{id:2,name:two},{name:three,id:3,pos:{x:5,y:6}}],id:9}',
    "{'a b':1,it's:2,x/y:{z:3},a:[{id:1},{id:2}],a:{b:8}}", '{a:{id:{id:1}},pos:{pos:{x:1},x:2}}',
]
ACTIONS = ['none', 'reject', 'reject0', 'reject1', 'rejectAll', 'clear', 'clear0', 'clearAll', 'stop', 'end', 'throw']


def lit(text):
    return json.dumps(text)


def attempt(body):
    return 'try { ' + body + ' } catch(Exception e) { return JsonProbe.kind(e); }'


def reader_cases():
    for doc in DOCS:
        yield READER, f'parse({STRING})', attempt(f'return JsonProbe.dump(new JsonReader().parse({lit(doc)}));')
    yield READER, '<init>()', 'var r=new JsonReader(); return r.isStopped();'
    yield READER, 'isStopped()', 'var r=new JsonReader(); r.stop(); var a=r.isStopped(); r.parse("1"); return a+","+r.isStopped();'
    yield READER, 'stop()', 'var r=new JsonReader(); r.stop(); return r.isStopped()+JsonProbe.dump(r.parse("[1]"));'
    for method, value in (('getDouble', '2.50'), ('getFloat', '0.1'), ('getLong', '-12'), ('getInt', '1.9'), ('getBoolean', '3')):
        yield READER, f'parse({STRING})', f'return new JsonReader().parse("{{a:{value}}}").{method}("a");'
    for doc, start, end in (('{a:1}', 0, 5), ('xx[1,2]yy', 2, 7), ('[1,2]', 0, 0), ('[1,2]', 5, 5), ('[1,2]', 0, 3), ('"ab"cd"', 0, 3), ('"ab\\"cd"', 0, 4), ('[1]', 0, 9), ('[1]', 2, 1), ('[1]', -1, 3)):
        data = f'JsonProbe.chars({lit(doc)}),{start},{end}'
        yield READER, f'parse({CHARS})', attempt(f'return JsonProbe.dump(new JsonReader().parse({data}));')
        yield SKIMMER, f'parse({CHARS})', f'var t=new JsonProbe(); var s=t.skimmer(""); ' + attempt(f's.parse({data}); return t.log;')
        yield MATCHER, f'parse({CHARS})', f'var t=new JsonProbe(); var m=t.matcher("(*)"); ' + attempt(f'm.parse({data}); return t.log;')
        yield MATCHER, f'parseValue({CHARS})', attempt(f'return JsonProbe.dump(new JsonMatcher().parseValue({data}));')
    for doc in STREAMS:
        for kind, sig in (('reader', IO_READER), ('stream', IO_STREAM)):
            data = f'JsonProbe.{kind}({lit(doc)})'
            for owner in (READER, BASE) if sig == IO_STREAM else (READER,):
                yield owner, f'parse({sig})', attempt(f'return JsonProbe.dump(new JsonReader().parse({data}));')
            yield SKIMMER, f'parse({sig})', 'var t=new JsonProbe(); var s=t.skimmer(""); ' + attempt(f's.parse({data}); return t.log;')
            yield MATCHER, f'parse({sig})', 'var t=new JsonProbe(); var m=t.matcher("(a)"); ' + attempt(f'm.parse({data}); return t.log;')
            yield MATCHER, f'parseValue({sig})', attempt(f'return JsonProbe.dump(new JsonMatcher().parseValue({data}));')
    for data in ('broken()', 'invalid()'):
        yield READER, f'parse({IO_READER if data == "broken()" else IO_STREAM})', 'var t=new JsonProbe(); ' + attempt(f'var v=new JsonReader().parse(t.{data}); return t.log+JsonProbe.dump(v);')
        yield READER, f'parse({IO_READER if data == "broken()" else IO_STREAM})', 'var t=new JsonProbe(); ' + f'try {{ new JsonReader().parse(t.{data}); }} catch(Exception e) {{ }} return t.log;'
    for doc in EVENTS + ['{stop:1,b:2}', '[1,{stop:[2]},3]']:
        # The protected callbacks report the grammar's own order of events.
        yield READER, f'parse({STRING})', 'var t=new JsonProbe(); var r=t.events("stop"); ' + attempt(f'var v=r.parse({lit(doc)}); return t.log+(v==null)+r.isStopped();')


def skimmer_cases():
    for doc in EVENTS + DOCS[36:]:
        yield SKIMMER, f'parse({STRING})', 'var t=new JsonProbe(); var s=t.skimmer(""); ' + f'try {{ s.parse({lit(doc)}); }} catch(Exception e) {{ return t.log+JsonProbe.kind(e); }} return t.log;'
    yield SKIMMER, '<init>()', 'var s=new JsonSkimmer(); s.parse("{a:1}"); return s.isStopped();'
    for doc in ('{a:1,stop:2,c:3}', '{a:1,stop:[2],c:3}', '{stop:{', '[1,2]'):
        for method in ('stop()', 'isStopped()'):
            yield SKIMMER, method, f'var t=new JsonProbe(); var s=t.skimmer("stop"); s.parse({lit(doc)}); return t.log+s.isStopped();'
    yield SKIMMER, 'isStopped()', 'var s=new JsonSkimmer(); s.stop(); var a=s.isStopped(); s.parse("1"); return a+","+s.isStopped();'
    for doc in ('{stop:"a\\tb"}', '{stop:"ab"}', '{stop:null}', '{stop:true}', '{stop:false}', '{stop:plain}', '{stop:""}', '{stop:"\\u0041"}', '{stop:"\\q"}', '{stop:"\\u1"}', '{stop:12}'):
        start = f'var t=new JsonProbe(); var s=t.skimmer("stop"); t.quiet=true; s.parse({lit(doc)}); var k=t.token; '
        for field in ('start', 'length', 'unescape', 'chars.length', 'type.ordinal()'):
            yield TOKEN, field.partition('.')[0], start + f'return k.{field};'
        yield TOKEN, 'toString()', start + attempt('return JsonProbe.clean(k.toString());')
        yield TOKEN, 'value()', start + attempt('return JsonProbe.dump(k.value());')
        for text in ('"ab"', '"a\\tb"', '"null"', '"A"', '""', 'null'):
            yield TOKEN, f'equalsString({STRING})', start + attempt(f'return k.equalsString({text});')
    move = 'var t=new JsonProbe(); var s=t.skimmer("stop"); s.parse("{stop:\\"abcdef\\"}"); var k=t.token; k.start=8; k.length=3; '
    yield TOKEN, 'start', move + 'return k.toString();'
    yield TOKEN, 'length', move + 'k.length=1; return k.toString()+k.equalsString("b");'
    yield TOKEN, 'chars', move + 'k.chars=JsonProbe.chars("0123456789abc"); return k.toString();'
    yield TOKEN, 'unescape', move + 'k.chars=JsonProbe.chars("01234567a\\\\n"); k.unescape=true; return JsonProbe.clean(k.toString());'
    yield TOKEN, 'type', move + 'k.type=TokenType.trueValue; return JsonProbe.dump(k.value());'


def matcher_cases():
    for pattern in PATTERNS:
        for doc in TREES:
            yield MATCHER, f'parseValue({STRING})', attempt(f'return JsonProbe.dump(new JsonMatcher({lit(pattern)}).parseValue({lit(doc)}));')
            yield MATCHER, f'parse({STRING})', 'var t=new JsonProbe(); ' + f'try {{ var m=t.matcher({lit(pattern)}); m.parse({lit(doc)}); return t.log+m.isStopped(); }} catch(Exception e) {{ return t.log+JsonProbe.kind(e); }}'
        yield MATCHER, f'addPattern({STRING})', attempt(f'return new JsonMatcher().addPattern({lit(pattern)});')
        yield MATCHER, f'addPattern({STRING},{PROCESSOR})', 'var t=new JsonProbe(); var m=new JsonMatcher("(b)"); ' + attempt(f'm.addPattern({lit(pattern)},t.processor(m,"P","none")); m.parse({lit(TREES[1])}); return t.log;')
    pairs = [('(a)', '(b)'), ('(a)', '(id)@'), ('items/*/(id)@', '**/(x)'), ('**/(id)@', 'items/*/(name)@'), ('', '(id)'), ('(id)', ''), ('(a)', '(a)'), ('*/(id[])', '(b)')]
    for one, two in pairs:
        for doc in TREES:
            yield MATCHER, f'<init>({STRING}[])', attempt(f'return JsonProbe.dump(new JsonMatcher({lit(one)},{lit(two)}).parseValue({lit(doc)}));')
            for action in ACTIONS:
                method = {'reject0': 'reject(int)', 'reject1': 'reject(int)', 'clear0': 'clear(int)', 'none': f'setProcessor({PROCESSOR})', 'throw': f'setProcessor({PROCESSOR})'}.get(action, action + '()')
                yield MATCHER, method, f'var t=new JsonProbe(); var m=new JsonMatcher({lit(one)},{lit(two)}); m.setProcessor(t.processor(m,"p","{action}")); ' + f'try {{ m.parse({lit(doc)}); return t.log+m.isStopped(); }} catch(Exception e) {{ return t.log+JsonProbe.kind(e); }}'
            yield PROCESSOR, f'process({VALUE})', f'var t=new JsonProbe(); var m=new JsonMatcher(); m.addPattern({lit(one)},t.processor(m,"a","reject")); m.addPattern({lit(two)},t.processor(m,"b","none")); m.setProcessor(t.processor(m,"c","none")); ' + attempt(f'm.parse({lit(doc)}); return t.log;')
    for doc in TREES:
        new = f'var t=new JsonProbe(); var m=new JsonMatcher("**/(id)@","**/(x)@","(*)"); m.setProcessor(t.processor(m,"p","none")); m.parse({lit(doc)}); '
        for method in ('path()', 'parent()', 'parent(int)', 'pattern()', 'depth()'):
            yield MATCHER, method, new + 'return t.log;'
        yield MATCHER, '<init>()', attempt(f'return JsonProbe.dump(new JsonMatcher().parseValue({lit(doc)}));')
        yield MATCHER, '<init>()', f'var t=new JsonProbe(); var m=t.matcher(); m.parse({lit(doc)}); m.parse("[0]"); return t.log;'
        yield MATCHER, f'parseValue({STRING})', attempt(f'var m=new JsonMatcher("(a)","b/(c)"); var a=JsonProbe.dump(m.parseValue({lit(doc)})); return a+JsonProbe.dump(m.parseValue("{{a:1,b:{{c:2}}}}"));')
    for doc in ('{a:1', '[1}', '{a:"\\x"}', '["open'):
        yield MATCHER, f'parse({STRING})', 'var t=new JsonProbe(); var m=t.matcher("(a)","(b)"); ' + f'try {{ m.parse({lit(doc)}); }} catch(Exception e) {{ t.log+=JsonProbe.kind(e); }} m.parse("{{a:5}}"); return t.log+m.depth()+m.path();'
    for call in ('reject()', 'reject(0)', 'rejectAll()', 'clear()', 'clear(0)', 'clearAll()', 'stop()'):
        yield MATCHER, re.sub(r'0', 'int', call), 'var m=new JsonMatcher("(a)"); ' + attempt(f'm.{call}; return "ok";')
    idle = 'var m=new JsonMatcher("(a)"); '
    for call in ('depth()', 'pattern()', 'path()', 'parent()', 'parent(1)', 'isStopped()'):
        owner = SKIMMER if call == 'isStopped()' else MATCHER
        yield owner, call.replace('1', 'int'), idle + f'return m.{call};'
        yield owner, call.replace('1', 'int'), idle + f'm.parse("{{a:1,b:2}}"); return m.{call};'
    yield MATCHER, 'end()', idle + 'm.end(); return m.isStopped();'
    yield MATCHER, f'setProcessor({PROCESSOR})', idle + 'm.setProcessor(null); return JsonProbe.dump(m.parseValue("{a:1}"));'
    yield MATCHER, f'addPattern({STRING})', idle + 'var a=m.addPattern("(b)"); var b=m.addPattern(""); return a+","+b+JsonProbe.dump(m.parseValue("{a:1,b:2}"));'
    yield MATCHER, f'addPattern({STRING})', 'var t=new JsonProbe(); var m=new JsonMatcher("(a)@"); m.setProcessor(t.processor(m,"p","add")); ' + attempt('m.parse("{a:1}"); return t.log;')
    yield MATCHER, f'parse({STRING})', 'var t=new JsonProbe(); var m=new JsonMatcher("(a)@"); m.setProcessor(t.processor(m,"p","parse")); ' + attempt('m.parse("{a:1}"); return t.log;')


def value_cases():
    for doc in (*TREES, '[]', '{}', '[1.5,2.0,true,null,"x y"]', '{a:1,b:2,c:3,d:4,e:5,f:6,g:7}', '{a:[1,2],b:[[]]}', '"text"', 'true', 'null', '1.5', '[{a:1},{b:[1,2,3]}]'):
        for output in ('json', 'javascript', 'minimal'):
            for method in ('prettyPrint', 'toJson'):
                yield VALUE, f'{method}({OUTPUT},{IO_WRITER})', attempt(f'var w=JsonProbe.sink(); new JsonReader().parse({lit(doc)}).{method}(OutputType.{output},w); return JsonProbe.clean(w.toString());')
    for doc in ('[]', '[1]', '{a:1,b:2}'):
        yield ITERATOR, f'<init>({VALUE})', f'var i=JsonProbe.iterator(new JsonReader().parse({lit(doc)})); var text=""; while(i.hasNext()) text+=JsonProbe.dump(i.next()); return text;'


def fixtures():
    for owner, method, body in (*reader_cases(), *skimmer_cases(), *matcher_cases(), *value_cases()):
        # JsonMatcher overrides only parse(char[],int,int) and inherits the rest.
        inherited = owner == MATCHER and method.startswith('parse(') and CHARS not in method
        yield SKIMMER if inherited else owner, method, body


TYPES = {
    READER: 'new JsonReader()', BASE: 'new JsonReader()', SKIMMER: 'new JsonMatcher()', MATCHER: 'new JsonMatcher()', TOKEN: 'JsonProbe.sample()',
    PROCESSOR: 'new JsonProbe().processor(null,"","none")', VALUE: 'new JsonValue(1)', ITERATOR: 'new JsonValue(1).iterator()', SETTINGS: 'new PrettyPrintSettings()',
}


def simple(owner):
    return owner.replace('$', '.').split('.')[-1]


def type_checks():
    for owner in TYPES:
        yield owner, '@type', f'jsonParse{simple(owner)}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'jsonParseCase{i}()'


def ts(body):
    # Only code outside string literals changes.
    parts = re.split(r'("(?:[^"\\]|\\.)*")', body)
    for i in range(0, len(parts), 2):
        part = parts[i].replace('catch(Exception e)', 'catch(e:any)')
        parts[i] = re.sub(r'\bvar (\w+)=', r'let \1:any=', part)
    return ''.join(parts)


def helpers(language):
    java = language == 'java'
    for owner, value in TYPES.items():
        name = simple(owner)
        if java:
            yield f'static Object jsonParse{name}Type() {{ Object wide={value}; Object other=new Rectangle(); return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function jsonParse{name}Type() {{ const wide:unknown={ts(value)}; return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},new Rectangle()); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        if java:
            yield f'static Object jsonParseCase{i}() {{ {body} }}\n'
        else:
            yield f'function jsonParseCase{i}():any {{ {ts(body)} }}\n'


JAVA = '''package probes;
import com.badlogic.gdx.utils.*;
import com.badlogic.gdx.utils.JsonSkimmer.JsonToken;
import java.io.*;
import java.nio.charset.StandardCharsets;
public class JsonProbe {
    public String log = "";
    public boolean quiet;
    public JsonToken token;
    public static String clean(String text) {
        if (text == null) return "null";
        StringBuilder out = new StringBuilder();
        int zeros = 0;
        for (int i = 0; i < text.length(); i++) {
            char c = text.charAt(i);
            if (c == 0) { zeros++; continue; }
            if (c < 32) out.append('~').append((int) c).append('~'); else out.append(c);
        }
        return zeros == 0 ? out.toString() : out + "~" + zeros + " zeros~";
    }
    public static String kind(Exception e) {
        String name = e.getClass().getSimpleName();
        boolean own = e instanceof SerializationException || name.equals("IllegalArgumentException");
        return own ? clean(name + ":" + e.getMessage()) : name;
    }
    public static String dump(JsonValue v) {
        if (v == null) return "null";
        String text = v.type().ordinal() + (v.name == null ? "" : "'" + clean(v.name) + "'");
        if (v.isValue()) return text + ":" + clean(v.asString()) + ";";
        text += "(" + v.size + " ";
        for (JsonValue child = v.child; child != null; child = child.next) text += dump(child);
        return text + ")";
    }
    public static char[] chars(String text) { return text.toCharArray(); }
    public static Reader reader(String text) { return new StringReader(text); }
    public static InputStream stream(String text) { return new ByteArrayInputStream(text.getBytes(StandardCharsets.UTF_8)); }
    public static Writer sink() { return new StringWriter(); }
    public static JsonValue.JsonIterator iterator(JsonValue value) { return value.new JsonIterator(); }
    public Reader broken() {
        return new Reader() {
            public int read(char[] data, int offset, int length) throws IOException { log += "read;"; throw new IOException("gone"); }
            public void close() throws IOException { log += "close;"; throw new IOException("closed"); }
        };
    }
    public InputStream invalid() {
        byte[] bytes = {'"', 'a', (byte) 0xff, 'b', (byte) 0xc3, '"'};
        return new ByteArrayInputStream(bytes) { public void close() throws IOException { log += "close;"; } };
    }
    public static JsonToken sample() { JsonProbe probe = new JsonProbe(); probe.skimmer("").parse("5"); return probe.token; }
    private static String show(JsonToken name) { return name == null ? "-" : clean(name.toString()); }
    public JsonSkimmer skimmer(String last) {
        return new JsonSkimmer() {
            protected void push(JsonToken name, boolean object) {
                log += "push " + show(name) + object + ";";
                if (name != null && name.equalsString(last)) stop();
            }
            protected void pop() { log += "pop;"; }
            protected void value(JsonToken name, JsonToken value) {
                token = value;
                if (!quiet) log += show(name) + "=" + value.type.ordinal() + show(value) + "," + value.start + "," + value.length + value.unescape + ";";
                if (name != null && name.equalsString(last)) stop();
            }
        };
    }
    public JsonReader events(String last) {
        return new JsonReader() {
            private void add(String text, String name) { log += clean(text + name) + ";"; if (last.equals(name)) stop(); }
            protected void startObject(String name) { add("object ", name); }
            protected void startArray(String name) { add("array ", name); }
            protected void pop() { log += "pop;"; }
            protected void string(String name, String value) { add("string " + value + " ", name); }
            protected void number(String name, double value, String text) { add("number " + text + " ", name); }
            protected void number(String name, long value, String text) { add("number " + text + " ", name); }
            protected void bool(String name, boolean value) { add("bool " + value + " ", name); }
        };
    }
    public JsonMatcher matcher(String... patterns) {
        return new JsonMatcher(patterns) {
            protected void parseStart() { log += "start;"; }
            protected void parseEnd() { log += "end;"; }
            protected void process(JsonValue value) { log += pattern() + "<" + path() + ">" + depth() + dump(value) + ";"; }
        };
    }
    public JsonMatcher.Processor processor(JsonMatcher m, String tag, String action) {
        return new JsonMatcher.Processor() {
            public void process(JsonValue value) {
                log += tag + m.pattern() + "<" + m.path() + ">" + m.parent() + "," + m.parent(1) + "," + m.depth() + dump(value) + ";";
                switch (action) {
                case "reject": m.reject(); break;
                case "reject0": m.reject(0); break;
                case "reject1": m.reject(1); break;
                case "rejectAll": m.rejectAll(); break;
                case "clear": m.clear(); break;
                case "clear0": m.clear(0); break;
                case "clearAll": m.clearAll(); break;
                case "stop": m.stop(); break;
                case "end": m.end(); break;
                case "add": m.addPattern("(b)"); break;
                case "parse": m.parse("{b:1}"); break;
                case "throw": throw new IllegalStateException("handler");
                }
            }
        };
    }
}
'''
TS = '''
const units=(text:string)=>{ const data:number[]=[]; for(let i=0;i<text.length;i++) data.push(text.charCodeAt(i)); return data; };
const source=(data:number[])=>({at:0, read(into:number[],offset:number,length:number){
    if(length===0) return 0;
    if(this.at>=data.length) return -1;
    let n=0; while(n<length && this.at<data.length) into[offset+n++]=data[this.at++];
    return n; }, close(){}});
const show=(name:any)=>name===null ? "-" : JsonProbe.clean(name.toString());
export class JsonProbe {
    log=""; quiet=false; token:any=null;
    static clean(text:string|null):string {
        if(text===null) return "null";
        let out="", zeros=0;
        for(let i=0;i<text.length;i++){ const c=text.charCodeAt(i); if(c===0) zeros++; else out+=c<32 ? "~"+c+"~" : text[i]; }
        return zeros===0 ? out : out+"~"+zeros+" zeros~";
    }
    static kind(e:any):string { return e.name==="SerializationException" || e.name==="IllegalArgumentException" ? JsonProbe.clean(e.name+":"+e.message) : e.name; }
    static dump(v:any):string {
        if(v===null) return "null";
        let text=v.type().ordinal()+(v.name===null ? "" : "'"+JsonProbe.clean(v.name)+"'");
        if(v.isValue()) return text+":"+JsonProbe.clean(v.asString())+";";
        text+="("+v.size+" ";
        for(let child=v.child;child!==null;child=child.next) text+=JsonProbe.dump(child);
        return text+")";
    }
    static chars(text:string){ return units(text); }
    static reader(text:string){ return source(units(text)); }
    static stream(text:string){ return new TextEncoder().encode(text); }
    static sink():any { return {text:"", write(more:any){ this.text+=more; }, toString(){ return this.text; }}; }
    static iterator(value:any):any { return new JsonIterator(value); }
    broken():any {
        const probe=this;
        return {read(){ probe.log+="read;"; const e=new Error("gone"); e.name="IOException"; throw e; }, close(){ probe.log+="close;"; throw new Error("closed"); }};
    }
    invalid():any {
        const probe=this, bytes=source([34,97,-1,98,-61,34]);
        return {chars:false, read(into:number[],offset:number,length:number){ return bytes.read(into,offset,length); }, close(){ probe.log+="close;"; }};
    }
    static sample():any { const probe=new JsonProbe(); probe.skimmer("").parse("5"); return probe.token; }
    skimmer(last:string):any {
        const s=new JsonSkimmer(), probe=this;
        s.push=(name:any,object:boolean)=>{ probe.log+="push "+show(name)+object+";"; if(name!==null && name.equalsString(last)) s.stop(); };
        s.pop=()=>{ probe.log+="pop;"; };
        s.value=(name:any,value:any)=>{
            probe.token=value;
            if(!probe.quiet) probe.log+=show(name)+"="+value.type.ordinal()+show(value)+","+value.start+","+value.length+value.unescape+";";
            if(name!==null && name.equalsString(last)) s.stop();
        };
        return s;
    }
    events(last:string):any {
        const r=new JsonReader(), probe=this;
        const add=(text:string,name:any)=>{ probe.log+=JsonProbe.clean(text+name)+";"; if(name===last) r.stop(); };
        r.startObject=(name:any)=>add("object ",name);
        r.startArray=(name:any)=>add("array ",name);
        r.pop=()=>{ probe.log+="pop;"; };
        r.string=(name:any,value:any)=>add("string "+value+" ",name);
        r.number=(name:any,value:number,text:string)=>add("number "+text+" ",name);
        r.bool=(name:any,value:boolean)=>add("bool "+value+" ",name);
        return r;
    }
    matcher(...patterns:any[]):any {
        const m=new JsonMatcher(...patterns), probe=this;
        m.parseStart=()=>{ probe.log+="start;"; };
        m.parseEnd=()=>{ probe.log+="end;"; };
        m.process=(value:any)=>{ probe.log+=m.pattern()+"<"+m.path()+">"+m.depth()+JsonProbe.dump(value)+";"; };
        return m;
    }
    processor(m:any,tag:string,action:string):any {
        const probe=this;
        const handler:any={process(value:any){
            probe.log+=tag+m.pattern()+"<"+m.path()+">"+m.parent()+","+m.parent(1)+","+m.depth()+JsonProbe.dump(value)+";";
            if(action==="reject") m.reject();
            else if(action==="reject0") m.reject(0);
            else if(action==="reject1") m.reject(1);
            else if(action==="rejectAll") m.rejectAll();
            else if(action==="clear") m.clear();
            else if(action==="clear0") m.clear(0);
            else if(action==="clearAll") m.clearAll();
            else if(action==="stop") m.stop();
            else if(action==="end") m.end();
            else if(action==="add") m.addPattern("(b)");
            else if(action==="parse") m.parse("{b:1}");
            else if(action==="throw") { const e=new Error("handler"); e.name="IllegalStateException"; throw e; }
        }};
        handler["[[java:com.badlogic.gdx.utils.JsonMatcher.Processor]]"]=true;
        return handler;
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/JsonProbe.java').write_text(JAVA)
    records = f'{ROOT}/modules/gdx/records.c'
    (directory/'jsonprobe.ts').write_text(f'import {{JsonIterator, JsonMatcher, JsonReader, JsonSkimmer}} from "{records}";\n' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.JsonProbe jsonprobe.ts\n')
    # json_cases already imports JsonValue and PrettyPrintSettings.
    names = [owner for owner in TYPES if owner not in (VALUE, SETTINGS)]
    java = 'import probes.JsonProbe;\n' + ''.join(f'import {owner.replace("$", ".")};\n' for owner in names)
    listed = ', '.join(simple(owner) for owner in names)
    return java, f'import {{JsonProbe}} from "./jsonprobe.ts";\nimport {{{listed}}} from "{records}";\n'
