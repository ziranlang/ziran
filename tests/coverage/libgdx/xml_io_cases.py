"""XmlReader and XmlWriter: documents, streams, files, events and written output."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
UTIL = 'com.badlogic.gdx.utils.'
READER, WRITER = UTIL + 'XmlReader', UTIL + 'XmlWriter'
S, O, CHARS = 'java.lang.String', 'java.lang.Object', 'char[],int,int'

DOCS = [
    '', ' ', 'x', '<', '<a', '<a>', '<a/>', '<a />', '<a / >', '< a/>', '<a></a>', '<a>text</a>', '<a> two words \n</a>', '<a>\n\t</a>', ' <a/>', '<a/> ',
    '<a><b/></a>', '<a><b/><b/><c>x</c></a>', '<a>x<b/>y</a>', '<a> x <b/> y <c/> z </a>', '<a><b></a></b>', '<a></b>', '<a></a></a>', '</a>', '<a/></a>',
    '<a/>tail', '<a/><b/>', '<a><b>', '<a b="1"/>', "<a b='1'/>", '<a b="1" c="2" d=""/>', '<a b="1"c="2"/>', '<a b = "1" />', '<a b=1/>', '<a b/>', '<a b=>', '<a b="1',
    '<a b="1">x</a>', '<a b="x y" c=\' z \'>t</a>', '<a b="1" b="2"/>', '<a b="<"/>', '<a b=">"/>', '<a b="it\'s"/>', "<a b='\"'/>", '<a\tb="1"\nc="2"\r/>',
    '<a>&lt;&gt;&amp;&apos;&quot;</a>', '<a>a&lt;b&unknown;c</a>', '<a b="&quot;x&quot;&#x41;"/>', '<a>&#x20AC;&#x1F600;</a>', '<a>&#65;</a>', '<a>&lt</a>', '<a>& b;</a>', '<a>;&&;</a>',
    '<a>&#x;</a>', '<a>&#xzz;</a>', '<a>&#x-1;</a>', '<a>&#x+41;</a>', '<a>&#xFFFFFFFFF;</a>', '<a>&lt; </a>', '<a>x &amp; </a>',
    '<!-- c --><a/>', '<a><!-- c --></a>', '<a>x<!-- c -->y</a>', '<!----><a/>', '<!-- a -- b --><a/>', '<!-- open', '<a><!-- <b/> --></a>', '<a/><!-- end -->',
    '<?xml version="1.0"?><a/>', '<?xml version="1.0"?>\n<!DOCTYPE a>\n<a>\n<b/>\n</a>', '<!DOCTYPE a [<!ELEMENT a>]><a/>', '<?p', '<!', '<!>', '<?><a/>',
    '<a><![CDATA[x < y & z]]></a>', '<a>1<![CDATA[2]]>3</a>', '<a><![CDATA[]]></a>', '<a><![CDATA[]]]]></a>', '<a><![CDATA[open]]</a>', '<a><![CDAT[x]]></a>', '<![CDATA[x]]>',
    '<a.b-c:d_e f.g="1"/>', '<é ü="ö">ñ😀</é>', '<a/b>', '<a//>', '<a b="1"/ >', '<a>\n\n<b c></a>', '<a>\n\n</' + 'x' * 50, '<a ' + 'b="1" ' * 8 + '=/>', '<a>' + '<b>' * 12 + 'deep' + '</b>' * 12 + '</a>',
    '<a b="\n">\r\n x \r\n y \r\n</a>', '<A>x</a>', '<1/>', '<a><b/>x<b/></a>', '<a>x</a >', '<a>x</ a>', '<a>]]></a>',
]
STREAMS = ['', '<a b="é">x😀</a>', '<a', '<a>' + 'x' * 1020 + '</a>', '<a>' + 'y' * 1017 + '</a>', '<a>' + '<b/>' * 600 + '</a>', '<!-- open']
RANGES = [('<a/>', 0, 4), ('  <a/>', 2, 6), ('<a/>xx', 0, 4), ('<a/>xx', 0, 0), ('<a>b</a>', 0, 5), ('<a/>', 4, 4), ('<a/>', 0, 9), ('<!-- x --><a/>', 0, 5), ('xx<a/>', 2, 4), ('<a/>', -1, 4)]


def lit(text):
    return json.dumps(text)


def attempt(body):
    return 'var t=new XmlProbe(); try { ' + body + ' } catch(Exception e) { return t.log+XmlProbe.kind(e); }'


def fixtures():
    for doc in DOCS:
        yield READER, f'parse({S})', attempt(f'return XmlProbe.dump(new XmlReader().parse({lit(doc)}));')
        yield READER, f'parse({S})', attempt(f't.events().parse({lit(doc)}); return t.log;')
        # A failed parse leaves its open elements to the next one.
        yield READER, f'parse({S})', attempt(f'var r=new XmlReader(); try {{ r.parse({lit(doc)}); }} catch(Exception e) {{ t.log+=XmlProbe.kind(e); }} return t.log+XmlProbe.dump(r.parse("<z>&lt;</z>"));')
    for doc, start, end in RANGES:
        yield READER, f'parse({CHARS})', attempt(f'return XmlProbe.dump(new XmlReader().parse(XmlProbe.chars({lit(doc)}),{start},{end}));')
    for doc in STREAMS:
        for kind, sig in (('reader', 'java.io.Reader'), ('stream', 'java.io.InputStream')):
            yield READER, f'parse({sig})', attempt(f'return XmlProbe.dump(new XmlReader().parse(XmlProbe.{kind}({lit(doc)})));')
        yield READER, 'parse(com.badlogic.gdx.files.FileHandle)', attempt(f'return XmlProbe.dump(new XmlReader().parse(t.file({lit(doc)})));')
    yield READER, 'parse(com.badlogic.gdx.files.FileHandle)', attempt('new XmlReader().parse(t.absent()); return "read";')
    yield READER, 'parse(java.io.Reader)', attempt('new XmlReader().parse(t.broken()); return "read";')
    yield READER, '<init>()', 'return new XmlReader().parse("<a/>").getName();'
    yield READER, f'parse({S})', attempt('var r=t.events(); r.parse("<a b=\\"&my;\\">&my;</a>"); return t.log;')

    new = 'var s=XmlProbe.sink(); var w=new XmlWriter(s); '
    wide = '"' + 'w' * 65 + '"'
    chains = {
        f'element({S})': ['element("a").pop()', 'element("a").element("b").pop().pop()', 'element("a").element("b").element("c").pop().element("d").pop().pop().pop()', 'element("a")'],
        f'element({S},{O})': ['element("a","t")', 'element("a").element("b","1").element("c",null).pop()', f'element("a").element("b",{wide}).pop()', 'element("a",7)', 'element("a",true)', 'element("a","")'],
        f'attribute({S},{O})': ['element("a").attribute("b","1").attribute("c",null).pop()', 'element("a").attribute("b",3).text("x").pop()', 'attribute("b","1")', 'element("a").text("x").attribute("b","1")', 'element("a").attribute("b","<\\"&>").pop()'],
        f'text({O})': ['element("a").text("x").pop()', 'element("a").text("x").text("y").pop()', f'element("a").text({wide}).pop()', f'element("a").element("b").text({wide}).pop().text("x").pop()', 'text("x")', 'element("a").text(null).pop()', 'element("a").text(5).element("b").pop().pop()', 'element("a").text(' + '"' + 'w' * 64 + '"' + ').pop()'],
        'pop()': ['pop()', 'element("a").pop().pop()', 'element("a").pop().element("b").pop()'],
        'close()': ['close()', 'element("a").element("b").text("x").close()', 'element("a").element("b").close()'],
        'flush()': ['flush()', 'element("a").flush()'],
    }
    for method, calls in chains.items():
        for call in calls:
            yield WRITER, method, 'var t=new XmlProbe(); ' + new + f'try {{ w.{call}; }} catch(Exception e) {{ return s.toString()+XmlProbe.kind(e); }} return s.toString()+w.indent;'
    yield WRITER, '<init>(java.io.Writer)', attempt(new + 'w.element("a"); w.pop(); return s.toString();')
    for start in (0, 1, 3, -2):
        yield WRITER, 'indent', attempt(new + f'w.indent={start}; w.element("a").element("b").text("x").pop().text({wide}).pop(); return s.toString()+w.indent;')
    for part in ('0,3', '1,1', '0,0'):
        yield WRITER, f'write({CHARS})', attempt(new + f'w.element("a"); w.write(XmlProbe.chars("xyz"),{part}); w.pop(); return s.toString();')
    yield WRITER, 'close()', attempt('var s=t.closing(); var w=new XmlWriter(s); w.element("a").text("b"); w.flush(); w.close(); return t.log;')


CHECKS = {READER: 'new XmlReader()', WRITER: 'new XmlWriter(XmlProbe.sink())'}


def simple(owner):
    return owner.split('.')[-1]


def type_checks():
    for owner in CHECKS:
        yield owner, '@type', f'xmlIo{simple(owner)}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'xmlIoCase{i}()'


def ts(body):
    # Only code outside string literals changes.
    parts = re.split(r'("(?:[^"\\]|\\.)*")', body)
    for i in range(0, len(parts), 2):
        part = parts[i].replace('catch(Exception e)', 'catch(e:any)')
        parts[i] = re.sub(r'\bvar (\w+)=', r'let \1:any=', part)
    return ''.join(parts)


def helpers(language):
    java = language == 'java'
    for owner, value in CHECKS.items():
        name = simple(owner)
        if java:
            yield f'static Object xmlIo{name}Type() {{ Object wide={value}; Object other=new Rectangle(); return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function xmlIo{name}Type() {{ const wide:unknown={value}; return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},new Rectangle()); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        if java:
            yield f'static Object xmlIoCase{i}() {{ {body} }}\n'
        else:
            yield f'function xmlIoCase{i}():any {{ {ts(body)} }}\n'


JAVA = r'''package probes;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.files.FileHandleStream;
import com.badlogic.gdx.utils.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
public class XmlProbe {
    public String log = "";
    static String clean(String text) { return text == null ? "null" : text.replace("\n", "|").replace("\r", "^").replace("\t", "~"); }
    static String near(String text) { return text == null ? "null" : text.replace("\0", "0"); }
    public static String kind(Exception e) {
        boolean told = e instanceof SerializationException || e instanceof IllegalStateException;
        return "!" + e.getClass().getSimpleName() + (told ? ":" + clean(near(e.getMessage())) : "");
    }
    public static String dump(XmlReader.Element element) {
        if (element == null) return "none";
        String text = "<" + clean(element.getName());
        if (element.getAttributes() != null) {
            ArrayList<String> names = new ArrayList<>();
            for (String name : element.getAttributes().keys()) names.add(name);
            Collections.sort(names);
            for (String name : names) text += " " + name + "=" + clean(element.getAttribute(name));
        }
        text += ">" + (element.getText() == null ? "none" : "'" + clean(element.getText()) + "'");
        for (int i = 0; i < element.getChildCount(); i++) text += dump(element.getChild(i)) + (element.getChild(i).getParent() == element);
        return text;
    }
    public static char[] chars(String text) { return text.toCharArray(); }
    public static Reader reader(String text) { return new StringReader(text); }
    public static InputStream stream(String text) { return new ByteArrayInputStream(text.getBytes(StandardCharsets.UTF_8)); }
    public FileHandle file(String text) {
        return new FileHandleStream("room/doc.xml") { public InputStream read() { log += "read;"; return stream(text); } };
    }
    public FileHandle absent() { return new FileHandle("/gdxprobe/none.xml"); }
    public Reader broken() {
        return new Reader() {
            public int read(char[] data, int offset, int length) throws IOException { throw new IOException("gone"); }
            public void close() { log += "close;"; }
        };
    }
    public static Writer sink() { return new StringWriter() { public String toString() { return clean(super.toString()); } }; }
    public Writer closing() {
        return new Writer() {
            public void write(char[] data, int offset, int length) { log += clean(new String(data, offset, length)); }
            public void flush() { log += "flush;"; }
            public void close() { log += "close;"; }
        };
    }
    public XmlReader events() {
        return new XmlReader() {
            protected void open(String name) { log += "open " + clean(name) + ";"; super.open(name); }
            protected void attribute(String name, String value) { log += "attribute " + name + "=" + clean(value) + ";"; super.attribute(name, value); }
            protected String entity(String name) { log += "entity " + name + ";"; return name.equals("my") ? "own" : super.entity(name); }
            protected void text(String text) { log += "text " + clean(text) + ";"; super.text(text); }
            protected void close() { log += "close;"; super.close(); }
        };
    }
}
'''

TS = r'''
export class XmlProbe {
    log = "";
    static clean(text:any):string { return text===null || text===undefined ? "null" : text.split("\n").join("|").split("\r").join("^").split("\t").join("~"); }
    static kind(e:any):string {
        const told=e.name==="SerializationException" || e.name==="IllegalStateException";
        return "!"+e.name+(told ? ":"+(e.message===null || e.message===undefined ? "null" : XmlProbe.clean(e.message.split("\0").join("0"))) : "");
    }
    static dump(element:any):string {
        if(element===null) return "none";
        let text="<"+XmlProbe.clean(element.getName());
        if(element.getAttributes()!==null) {
            const names:string[]=[];
            const entries=element.getAttributes().entries();
            while(entries.hasNext()) names.push(entries.next().key);
            for(const name of names.sort()) text+=" "+name+"="+XmlProbe.clean(element.getAttribute(name));
        }
        text+=">"+(element.getText()===null ? "none" : "'"+XmlProbe.clean(element.getText())+"'");
        for(let i=0;i<element.getChildCount();i++) text+=XmlProbe.dump(element.getChild(i))+(element.getChild(i).getParent()===element);
        return text;
    }
    static chars(text:string):any { const out:number[]=[]; for(let i=0;i<text.length;i++) out.push(text.charCodeAt(i)); return out; }
    static source(data:number[],chars:boolean):any {
        let at=0;
        return {chars, close(){}, read(into:number[],offset:number,length:number){
            if(length===0) return 0;
            if(at===data.length) return -1;
            let count=0;
            while(count<length && at<data.length) into[offset+count++]=data[at++];
            return count;
        }};
    }
    static reader(text:string):any { return XmlProbe.source(XmlProbe.chars(text),true); }
    static stream(text:string):any { const out:number[]=[]; for(const byte of new TextEncoder().encode(text)) out.push(byte>127 ? byte-256 : byte); return XmlProbe.source(out,false); }
    file(text:string):any {
        const probe=this, file:any=new FileHandleStream("room/doc.xml");
        file.read=()=>{ probe.log+="read;"; return XmlProbe.stream(text); };
        return file;
    }
    absent():any { return new FileHandle("/gdxprobe/none.xml"); }
    broken():any {
        const probe=this;
        return {read(){ const e=new Error("gone"); e.name="IOException"; throw e; }, close(){ probe.log+="close;"; }};
    }
    static sink():any { return {text:"", write(more:any,offset=0,length=0){ if(typeof more==="string") this.text+=more; else for(let i=0;i<length;i++) this.text+=String.fromCharCode(more[offset+i]); }, flush(){}, close(){}, toString(){ return XmlProbe.clean(this.text); }}; }
    closing():any {
        const probe=this;
        return {write(more:any){ probe.log+=XmlProbe.clean(more); }, flush(){ probe.log+="flush;"; }, close(){ probe.log+="close;"; }};
    }
    events():any {
        const r:any=new XmlReader(), probe=this;
        const open=r.open, attribute=r.attribute, entity=r.entity, text=r.text, close=r.close;
        r.open=(name:string)=>{ probe.log+="open "+XmlProbe.clean(name)+";"; open(name); };
        r.attribute=(name:string,value:string)=>{ probe.log+="attribute "+name+"="+XmlProbe.clean(value)+";"; attribute(name,value); };
        r.entity=(name:string)=>{ probe.log+="entity "+name+";"; return name==="my" ? "own" : entity(name); };
        r.text=(value:string)=>{ probe.log+="text "+XmlProbe.clean(value)+";"; text(value); };
        r.close=()=>{ probe.log+="close;"; close(); };
        return r;
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/XmlProbe.java').write_text(JAVA)
    module = f'{ROOT}/modules/gdx/'
    (directory/'xmlprobe.ts').write_text(f'import {{FileHandle, FileHandleStream}} from "{module}files.c";\nimport {{XmlReader}} from "{module}records.c";\n' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.XmlProbe xmlprobe.ts\n')
    java = 'import probes.XmlProbe;\n' + ''.join(f'import {owner};\n' for owner in CHECKS)
    return java, f'import {{XmlProbe}} from "./xmlprobe.ts";\nimport {{XmlReader, XmlWriter}} from "{module}records.c";\n'
