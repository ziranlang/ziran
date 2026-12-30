"""Objects written as JSON and read back with Json, on the JVM and ZX.
ObjectTrace holds the classes of an app, its serializers and the texts that they give."""
import re
from pathlib import Path

from particle_batch_cases import BEGIN as SPECK_BEGIN, END
from pixmap_cases import FAIL
from particle_batch_cases import ts as convert
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
U = 'com.badlogic.gdx.utils.'
JSON, VALUE, FILE, MODE = U+'Json', U+'JsonValue', 'com.badlogic.gdx.files.FileHandle', U+'JsonWriter$OutputType'
C, S, O, W, R, B = 'java.lang.Class', 'java.lang.String', 'java.lang.Object', 'java.io.Writer', 'java.io.Reader', 'java.io.InputStream'
READONLY, SERIALIZER, SERIAL = (JSON+n for n in ('$ReadOnlySerializer', '$Serializer', '$Serializable'))
PRETTY = VALUE+'$PrettyPrintSettings'
BEGIN = SPECK_BEGIN.replace('ParticleTrace', 'ObjectTrace')+'var j=new Json(); '
V = 'com.badlogic.gdx.math.Vector2'


def safe(body):
    return f'try {{ {body} }} {FAIL} '


def brief(body):
    return safe(body).replace('g.fault(e)', 'g.brief(e)')


def options():
    point = 'var v=new Vector2(2,0); '
    for value in ('true', 'false'):
        yield JSON, 'setIgnoreUnknownFields(boolean)', BEGIN+f'j.setIgnoreUnknownFields({value}); g.log+=j.getIgnoreUnknownFields(); '+safe('g.at(j.fromJson(Vector2.class,"{x:4,z:1}"));')+END
        yield JSON, 'setQuoteLongValues(boolean)', BEGIN+f'j.setOutputType(OutputType.json); j.setQuoteLongValues({value}); g.numbers(j);'+END
        yield JSON, 'setEnumNames(boolean)', BEGIN+f'j.setEnumNames({value}); g.log+=j.toJson(TextureWrap.Repeat)+j.toJson(TextureWrap.Repeat,null)+j.fromJson(TextureWrap.class,"Repeat"); '+safe('j.fromJson(TextureWrap.class,"Rep");')+END
        yield JSON, 'setUsePrototypes(boolean)', BEGIN+point+f'j.setUsePrototypes({value}); g.log+=j.toJson(v)+j.toJson(new Vector3(0,0,0));'+END
        yield JSON, 'setSortFields(boolean)', BEGIN+f'j.setSortFields({value}); j.setUsePrototypes(false); g.log+=j.toJson(new Color(0.5f,1,0,1)); g.toys(j);'+END
        yield JSON, 'setIgnoreDeprecated(boolean)', BEGIN+point+f'v.y=3; j.setDeprecated(Vector2.class,"y",true); j.setIgnoreDeprecated({value}); g.log+=j.toJson(v); g.at(j.fromJson(Vector2.class,"{{x:4,y:7}}"));'+END
        yield JSON, 'setReadDeprecated(boolean)', BEGIN+f'j.setDeprecated(Vector2.class,"y",true); j.setIgnoreDeprecated(true); j.setReadDeprecated({value}); g.at(j.fromJson(Vector2.class,"{{x:4,y:7}}"));'+END
    yield JSON, 'getIgnoreUnknownFields()', BEGIN+'g.log+=j.getIgnoreUnknownFields();'+END
    yield JSON, f'setDeprecated({C},{S},boolean)', BEGIN+safe('j.setDeprecated(Vector2.class,"w",true);')+'g.toys(j);'+END
    yield JSON, f'setElementType({C},{S},{C})', BEGIN+safe('j.setElementType(Vector2.class,"w",Color.class);')+'g.elements(j);'+END
    for mode in ('json', 'javascript', 'minimal'):
        yield JSON, f'setOutputType({MODE})', BEGIN+f'j.setOutputType(OutputType.{mode}); g.log+=j.toJson(new Vector2(1,2))+j.toJson("a b:c")+j.toJson("a:b");'+END
        yield JSON, f'<init>({MODE})', BEGIN+f'var k=new Json(OutputType.{mode}); g.log+=k.toJson(new Vector2(1,2))+k.prettyPrint(new Vector2(1,2));'+END
    yield JSON, '<init>()', BEGIN+'g.log+=j.toJson(new Vector2(1,2))+j.getIgnoreUnknownFields()+(j.getReader()!=null)+(j.getWriter()==null);'+END
    for name in ('null', '"type"'):
        yield JSON, f'setTypeName({S})', BEGIN+f'j.setTypeName({name}); g.log+=j.toJson(new Vector2(1,2),null)+j.toJson(TextureWrap.Repeat,null)+j.toJson(5,null); g.at(j.fromJson(Vector2.class,"{{type:{V},x:3}}"));'.replace('g.at(', safe('g.at(j.fromJson(Vector2.class,"{class:x,x:3}"));')+'g.at(' if name != 'null' else 'g.at(').replace(f'{{type:{V},x:3}}' if name == 'null' else '~', '{x:3}')+END
    tag = 'j.addClassTag("spot",Vector2.class); '
    yield JSON, f'addClassTag({S},{C})', BEGIN+tag+'g.log+=j.toJson(new Vector2(1,2),null); g.at(j.fromJson(null,"{class:spot,x:3}"));'+END
    yield JSON, f'getClass({S})', BEGIN+tag+'g.log+=g.same(g.tagged(j,"spot"),Vector2.class)+","+g.same(g.tagged(j,"none"),null);'+END
    yield JSON, f'getTag({C})', BEGIN+tag+'g.log+=j.getTag(Vector2.class)+","+(j.getTag(Vector3.class)==null);'+END
    yield JSON, f'setDefaultSerializer({SERIALIZER})', BEGIN+'j.setDefaultSerializer(g.serializer("d")); g.log+=j.fromJson(null,"{a:1}"); g.log+=j.toJson(new Vector2(1,2)); j.setDefaultSerializer(null); g.log+=g.text(j.fromJson(null,"{a:1}"));'+END
    yield JSON, f'setSerializer({C},{SERIALIZER})', BEGIN+'j.setSerializer(Vector2.class,g.serializer("s")); g.log+=j.toJson(new Vector2(1,2))+j.toJson(new Vector2(3,2),null)+j.fromJson(Vector2.class,"{x:1}")+j.fromJson(Vector2.class,"[4]")+j.fromJson(Vector2.class,"hey");'+END
    yield JSON, f'getSerializer({C})', BEGIN+'var s=g.serializer("s"); j.setSerializer(Vector2.class,s); g.log+=(j.getSerializer(Vector2.class)==s)+","+(j.getSerializer(Color.class)==null);'+END


def sinks(name, before, args):
    """toJson: text, file and writer."""
    types = {'': '', ',known': f',{C}', ',known,part': f',{C},{C}'}[args]
    given = args.replace('known', before[0]).replace('part', before[1])
    yield f'toJson({O}{types})', f'g.log+=j.toJson({name}{given});'
    yield f'toJson({O}{types},{FILE})', f'var f=g.file("o.json",null); j.toJson({name}{given},f); g.log+=f.readString()+(j.getWriter()==null);'
    yield f'toJson({O}{types},{W})', f'var w=g.sink(); j.toJson({name}{given},w); g.log+=g.sunk(w)+(j.getWriter()==null);'


def writes():
    lists = 'var l=g.some(); '
    for args in ('', ',known', ',known,part'):
        for name, kinds in (('new Vector2(1,2)', ('null', 'null')), ('l', ('Array.class', 'Vector2.class')), ('"text"', ('String.class', 'null')), ('null', ('null', 'null')), ('l', ('null', 'null')), ('new Color(1,0,0,1)', ('Color.class', 'null'))):
            for method, body in sinks(name, kinds, args):
                if name == 'null' and not args:
                    body = body.replace('toJson(null', 'toJson(g.nothing()')
                elif name == 'null' or (name == '"text"' and args):
                    continue
                yield JSON, method, BEGIN+lists+body+END
    for owner in ('Array', 'Queue', 'ObjectMap', 'OrderedMap', 'ArrayMap', 'IntMap', 'LongMap', 'ObjectIntMap', 'ObjectFloatMap', 'ObjectSet', 'IntSet', 'SnapshotArray'):
        for known, part in (('null', 'null'), (owner+'.class', 'null'), (owner+'.class', 'Integer.class'), ('ObjectMap.class', 'String.class')):
            yield JSON, f'toJson({O},{C},{C})', BEGIN+f'var h=g.held("{owner}"); '+brief(f'g.log+=j.toJson(h,{known},{part});')+END
    for body in ('new int[]{1,2,3}', 'new float[]{0.1f,2,1e9f}', 'g.texts("a","b c")', 'TextureWrap.Repeat', '5', '2.5f', 'true', 'new Vector3(1,0,0.1f)', 'new Rectangle(1,2,3,4)', 'new Circle(1,2,3)', 'new GridPoint2(1,2)', 'new Quaternion(1,2,3,4)', 'new Matrix3().setToScaling(2,3)', 'new Matrix4().setToScaling(2,3,4)', 'new Affine2().setToScaling(2,3)', 'new Ellipse(1,2,3,4)', 'new Polygon()', 'new GridPoint3(1,2,3)', 'new Vector3(1,2,3)', 'new Vector4(1,2,3,4)', 'new Plane(new Vector3(1,0,0),2)', 'new Ray(new Vector3(1,2,3),new Vector3(0,1,0))'):
        for args in ('', ',null'):
            yield JSON, f'toJson({O}{","+C if args else ""})', BEGIN+f'g.log+=j.toJson({body}{args});'+END
    yield JSON, f'toJson({O},{FILE})', BEGIN+safe('j.toJson(new Vector2(1,2),g.folder());').replace('g.fault(e)', '"no file"')+END
    yield JSON, f'toJson({O},{FILE})', BEGIN+'var f=g.file("o.json",null); g.broken(j,f);'+END
    out = BEGIN+'var w=g.sink(); j.setWriter(w); var v=new Vector2(1,2); var c=new Color(1,0.5f,0,1); '
    done = ' g.log+=g.sunk(w);'+END
    yield JSON, f'setWriter({W})', out+'var o=j.getWriter(); g.one(o); j.setWriter(o); g.log+=j.getWriter()==o;'+done
    yield JSON, 'getWriter()', out+'g.log+=j.getWriter()!=null;'+done
    yield JSON, 'writeObjectStart()', out+'j.writeObjectStart(); j.writeObjectEnd();'+done
    yield JSON, f'writeObjectStart({S})', out+'j.writeObjectStart(); j.writeObjectStart("in"); j.writeObjectEnd(); j.writeObjectEnd();'+done
    for kinds in ('Vector2.class,null', 'Vector2.class,Vector2.class', 'Vector2.class,Color.class'):
        yield JSON, f'writeObjectStart({C},{C})', out+f'j.writeObjectStart({kinds}); j.writeObjectEnd();'+done
        yield JSON, f'writeObjectStart({S},{C},{C})', out+f'j.writeObjectStart(); j.writeObjectStart("in",{kinds}); j.writeObjectEnd(); j.writeObjectEnd();'+done
    yield JSON, 'writeObjectEnd()', out+'j.writeObjectStart(); j.writeObjectStart("in"); j.writeObjectEnd(); j.writeObjectEnd();'+done
    yield JSON, 'writeArrayStart()', out+'j.writeArrayStart(); j.writeValue(1,Integer.class); j.writeArrayEnd();'+done
    yield JSON, f'writeArrayStart({S})', out+'j.writeObjectStart(); j.writeArrayStart("l"); j.writeArrayEnd(); j.writeObjectEnd();'+done
    yield JSON, 'writeArrayEnd()', out+'j.writeArrayStart(); j.writeArrayStart(); j.writeArrayEnd(); j.writeArrayEnd();'+done
    yield JSON, f'writeType({C})', out+'j.writeObjectStart(); j.writeType(Color.class); j.addClassTag("spot",Vector2.class); j.setTypeName("t"); j.writeType(Vector2.class); j.setTypeName(null); j.writeType(Vector2.class); j.writeObjectEnd();'+done
    yield JSON, f'writeFields({O})', out+'j.writeObjectStart(); j.writeFields(v); j.writeObjectEnd(); j.writeObjectStart(); j.writeFields(new Vector2()); j.writeObjectEnd();'.replace('} ', '} ')+done.replace('g.sunk(w)', 'g.sunk(w)')
    for args, types in (('"x"', S), ('"x",Color.class', f'{S},{C}'), ('"x","left"', f'{S},{S}'), ('"x","left",Color.class', f'{S},{S},{C}')):
        yield JSON, f'writeField({O},{types})', out+f'j.writeObjectStart(); j.writeField(v,{args}); '+safe(f'j.writeField(c,{args});')+' j.writeObjectEnd();'+done
    for value in ('"t"', '4', '1.5f', 'true', 'v', 'c', 'TextureWrap.Repeat', 'g.nothing()'):
        yield JSON, f'writeValue({S},{O})', out+f'j.writeObjectStart(); j.writeValue("n",{value}); j.writeObjectEnd();'+done
        if value != '"t"':
            yield JSON, f'writeValue({O})', out+f'j.writeValue({value});'+done
        for kind in ('null', 'Vector2.class', 'String.class'):
            yield JSON, f'writeValue({S},{O},{C})', out+f'j.writeObjectStart(); j.writeValue("n",{value},{kind}); j.writeObjectEnd();'+done
            if value != '"t"':
                yield JSON, f'writeValue({O},{C})', out+f'j.writeValue({value},{kind});'+done
    for kinds in ('null,null', 'Array.class,null', 'Array.class,Vector2.class'):
        yield JSON, f'writeValue({S},{O},{C},{C})', out+lists+f'j.writeObjectStart(); j.writeValue("n",l,{kinds}); j.writeObjectEnd();'+done
        yield JSON, f'writeValue({O},{C},{C})', out+lists+f'j.writeValue(l,{kinds});'+done


def reads():
    sources = {S: '"{TEXT}"', R: 'g.reader("{TEXT}")', B: 'g.stream("{TEXT}")', FILE: 'g.write("i.json","{TEXT}")'}
    for source, code in sources.items():
        for text in ('{x:1,y:2}', '{x:3}', '{}'):
            yield JSON, f'fromJson({C},{source})', BEGIN+f'g.at(j.fromJson(Vector2.class,{code.replace("{TEXT}", text)}));'+END
        yield JSON, f'fromJson({C},{C},{source})', BEGIN+f'var l=(Array)j.fromJson(Array.class,Vector2.class,{code.replace("{TEXT}", "[{x:1},{y:2}]")}); g.log+=l.size; g.at((Vector2)l.get(1));'+END
    broken = safe('j.fromJson(Vector2.class,g.write("i.json","{x:oops}"));').replace('g.fault(e)', 'g.clean(g.fault(e))')
    yield JSON, f'fromJson({C},{FILE})', BEGIN+broken+END
    yield JSON, f'fromJson({C},{C},{FILE})', BEGIN+broken.replace('Vector2.class,', 'Vector2.class,null,')+END
    yield JSON, f'fromJson({C},char[],int,int)', BEGIN+'g.at(j.fromJson(Vector2.class,g.letters("..{x:1,y:2}.."),2,11));'+END
    yield JSON, f'fromJson({C},{C},char[],int,int)', BEGIN+'var l=(Array)j.fromJson(Array.class,Vector2.class,g.letters("..[{x:1}].."),2,9); g.log+=l.size; g.at((Vector2)l.first());'+END
    texts = ('5', '2.75', '-3', '12e3', 'true', 'false', 'text', 'null', '""', '"5"', '"2.75"', '"true"', '99999999999', '[1,2]', '{a:1}', '{value:7}', 'Repeat')
    for text in texts:
        quoted = text.replace('"', '\\"')
        for kind in ('Integer', 'Float', 'Boolean', 'String', 'TextureWrap', 'Vector2'):
            yield JSON, f'readValue({C},{VALUE})', BEGIN+f'var d=new JsonReader().parse("{quoted}"); '+safe(f'g.any(j.readValue({kind}.class,d));')+END
        if text[0] not in '[{':
            yield JSON, f'readValue({C},{VALUE})', BEGIN+f'var d=new JsonReader().parse("{quoted}"); g.any(j.readValue(null,d));'+END
    for kind, text in (('Array', '[1,2]'), ('Array', '[{class:%s,x:3},[4]]' % V), ('Queue', '[5,6]'), ('ObjectMap', '{a:1}'), ('OrderedMap', '{a:1,b:2}'), ('ArrayMap', '{a:1,b:2}'), ('IntMap', '{1:2}'), ('LongMap', '{7:8}'), ('ObjectIntMap', '{a:1}'), ('ObjectFloatMap', '{a:1.5}'), ('ObjectSet', '{values:[1]}'), ('IntSet', '{values:[1]}'), ('IntMap', '{a:2}')):
        for part in ('null', 'Integer.class', 'String.class'):
            yield JSON, f'readValue({C},{C},{VALUE})', BEGIN+f'var d=new JsonReader().parse("{text}"); '+safe(f'g.held(j.readValue({kind}.class,{part},d));')+END
    data = BEGIN+'var d=new JsonReader().parse("{at:{x:1,y:2},l:[1,2],n:5}"); '
    yield JSON, f'readValue({S},{C},{VALUE})', data+'g.at(j.readValue("at",Vector2.class,d)); g.log+=j.readValue("n",Integer.class,d)+","+(j.readValue("no",Integer.class,d)==null);'+END
    yield JSON, f'readValue({S},{C},{O},{VALUE})', data+'g.log+=j.readValue("n",Integer.class,9,d)+","+j.readValue("no",Integer.class,9,d);'+END
    yield JSON, f'readValue({S},{C},{C},{VALUE})', data+'g.held(j.readValue("l",Array.class,Integer.class,d)); g.log+=j.readValue("no",Array.class,Integer.class,d)==null;'+END
    yield JSON, f'readValue({S},{C},{C},{O},{VALUE})', data+'var o=new Array(); g.held(j.readValue("l",Array.class,Integer.class,o,d)); g.log+=g.same(j.readValue("no",Array.class,Integer.class,o,d),o);'+END
    yield JSON, f'readValue({C},{C},{O},{VALUE})', data+'var o=new Array(); g.held(j.readValue(Array.class,Integer.class,o,d.get("l"))); g.log+=g.same(j.readValue(Array.class,Integer.class,o,null),o);'+END
    yield JSON, f'readValue({C},{VALUE})', BEGIN+safe('j.fromJson(Vector2.class,"{class:Nope}");')+safe('j.fromJson(Array.class,"{a:1}");')+safe('j.fromJson(Vector2.class,"[1]");')+END
    into = data+'var v=new Vector2(8,9); d=new JsonReader().parse("{x:1,left:2,bad:oops}"); '
    for args, types in (('"x"', S), ('"x",Color.class', f'{S},{C}'), ('"x","left"', f'{S},{S}'), ('"x","left",Color.class', f'{S},{S},{C}')):
        yield JSON, f'readField({O},{types},{VALUE})', into+f'j.readField(v,{args},d); g.at(v); '+safe(f'j.readField(v,{args.replace("x", "w")},d);')+(safe('j.readField(v,"x","bad"'+(',Color.class' if types.endswith(C) else '')+',d);') if 'left' in args else safe('j.readField(v,"y"'+(',Color.class' if types.endswith(C) else '')+',d); g.at(v);'))+END
    yield JSON, f'readFields({O},{VALUE})', into+safe('j.readFields(v,d);')+'g.at(v); j.setIgnoreUnknownFields(true); j.readFields(v,d); g.at(v); '+safe('j.readFields(v,new JsonReader().parse("{y:oops}"));')+END
    yield JSON, f'setReader({U}JsonReader)', BEGIN+'var r=new JsonReader(); j.setReader(r); g.log+=j.getReader()==r; g.at(j.fromJson(Vector2.class,"{x:1}"));'+END
    yield JSON, 'getReader()', BEGIN+'g.log+=(j.getReader()!=null)+","+(j.getReader()==j.getReader());'+END
    yield JSON, f'copyFields({O},{O})', BEGIN+'var a=new Vector2(1,2); var b=new Vector2(); j.copyFields(a,b); g.at(b); var c=new Vector3(4,5,6); j.copyFields(a,c); g.log+=g.n(c.x+c.y+c.z); '+safe('j.copyFields(c,a);')+END
    for args, types in (('', ''), (',0', ',int'), (',60', ',int'), (',g.pretty()', ','+PRETTY)):
        yield JSON, f'prettyPrint({O}{types})', BEGIN+f'g.log+=j.prettyPrint(g.some(){args});'+END
        yield JSON, f'prettyPrint({S}{types})', BEGIN+f'g.log+=j.prettyPrint("{{a:[1,2,{{b:c}}],d:true}}"{args});'+END


def contracts():
    yield SERIAL, f'write({JSON})', BEGIN+'g.serial(j,true);'+END
    yield SERIAL, f'read({JSON},{VALUE})', BEGIN+'g.serial(j,false);'+END
    yield SERIALIZER, f'write({JSON},{O},{C})', BEGIN+'j.setSerializer(Vector2.class,g.serializer("s")); g.log+=j.toJson(new Vector2(4,2));'+END
    yield SERIALIZER, f'read({JSON},{VALUE},{C})', BEGIN+'j.setSerializer(Vector2.class,g.serializer("s")); g.log+=j.fromJson(Vector2.class,"{x:4}");'+END
    yield READONLY, '<init>()', BEGIN+'g.log+=g.readonly()!=null;'+END
    yield READONLY, f'write({JSON},{O},{C})', BEGIN+'j.setSerializer(Vector2.class,g.readonly()); g.log+="<"+j.toJson(new Vector2(4,2))+">";'+END
    yield READONLY, f'read({JSON},{VALUE},{C})', BEGIN+'j.setSerializer(Vector2.class,g.readonly()); g.at(j.fromJson(Vector2.class,"{x:4}"));'+END
    for owner, text in ((U+'JsonWriter', 'JsonWriter w=new JsonWriter(s)'), (U+'JsonString', '')):
        for value in ('true', 'false'):
            yield owner, 'setQuoteLongValues(boolean)', BEGIN+f'g.quoted({"true" if text else "false"},{value});'+END
    for name in ('child', 'last', 'name', 'next', 'parent', 'prev', 'size'):
        yield VALUE, name+'()', BEGIN+f'g.links("{name}");'+END


def fixtures():
    for group in (options, writes, reads, contracts):
        yield from group()


def type_checks():
    for i, owner in enumerate((JSON, SERIALIZER, READONLY, SERIAL)):
        yield owner, TYPE, f'new ObjectTrace().family({i})'


def typed(body):
    """Java cannot tell a class from a file in a null at the end of toJson."""
    head, *calls = body.split('.toJson(')
    for call in calls:
        depth = at = 0
        while depth >= 0:
            depth += {'(': 1, ')': -1}.get(call[at], 0)
            at += 1
        if call[:at].endswith(',null)'):
            call = call[:at-5]+'g.noClass()'+call[at-1:]
        head += '.toJson('+call
    return head


def cases():
    yield from type_checks()
    for i, (owner, member, _) in enumerate(fixtures()):
        yield owner, member, f'jsonObjectCase{i}()'


def ts(body):
    body = body.replace('(Vector2)', '').replace('(Array)', '')
    body = body.replace('Array.class', 'GdxArray').replace('SnapshotGdxArray', 'SnapshotArray')
    body = body.replace('"no",GdxArray,Integer.class', '"no",GdxArray,Number').replace('new Array()', 'new GdxArray<any>()')
    body = re.sub(r'new int\[\]\{([^}]*)\}', r'[\1]', body)
    for name in ('Integer', 'Float'):
        body = body.replace(f'{name}.class', f'"{name}"')
    return convert(body)


def helpers(language):
    java = language == 'java'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object jsonObjectCase{i}() {{ {typed(body)} }}\n' if java else f'function jsonObjectCase{i}():any {{ {ts(body)} }}\n'


JAVA = r"""package probes;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.graphics.Color;
import com.badlogic.gdx.math.*;
import com.badlogic.gdx.utils.*;
import java.io.*;
public class ObjectTrace extends ParticleTrace {
    @Override public String fault(Exception e) { return e instanceof SerializationException ? clean(e.getMessage()).replace('\n', '|') : super.fault(e); }
    public String brief(Exception e) { String text = fault(e); int at = text.indexOf("|Serialization trace"); return at < 0 ? text : text.substring(0, at); }
    public void at(Vector2 v) { log += v == null ? "none;" : n(v.x) + "/" + n(v.y) + ";"; }
    public String text(Object o) { return o.toString(); }
    public boolean same(Object a, Object b) { return a == b; }
    public Class tagged(Json j, String tag) { return j.getClass(tag); }
    public Class noClass() { return null; }
    public Object nothing() { return null; }
    public String[] texts(String... all) { return all; }
    public char[] letters(String text) { return text.toCharArray(); }
    public Writer sink() { return new StringWriter(); }
    public String sunk(Writer w) { return w.toString(); }
    public Reader reader(String text) { return new StringReader(text); }
    public InputStream stream(String text) { return new ByteArrayInputStream(text.getBytes()); }
    public FileHandle folder() { FileHandle f = file("dir", null); f.mkdirs(); return f; }
    public Array<Vector2> some() { Array<Vector2> l = new Array<Vector2>(); l.add(new Vector2(1, 2)); l.add(new Vector2(0, 0.1f)); l.add(null); return l; }
    public Object held(String name) {
        switch (name) {
        case "Array": { Array<Object> v = new Array<Object>(); v.add(1); v.add("a"); return v; }
        case "SnapshotArray": { SnapshotArray<Object> v = new SnapshotArray<Object>(); v.add(1); return v; }
        case "Queue": { Queue<Object> v = new Queue<Object>(); v.addLast(1); v.addFirst("z"); return v; }
        case "ObjectMap": { ObjectMap<Object, Object> v = new ObjectMap<Object, Object>(); v.put("k", new Vector2(1, 0)); return v; }
        case "OrderedMap": { OrderedMap<Object, Object> v = new OrderedMap<Object, Object>(); v.put("k", 1); v.put(2, "x"); return v; }
        case "ArrayMap": { ArrayMap<Object, Object> v = new ArrayMap<Object, Object>(); v.put("k", 1); v.put("m", 2); return v; }
        case "IntMap": { IntMap<Object> v = new IntMap<Object>(); v.put(3, 1); return v; }
        case "LongMap": { LongMap<Object> v = new LongMap<Object>(); v.put(4, 1); return v; }
        case "ObjectIntMap": { ObjectIntMap<Object> v = new ObjectIntMap<Object>(); v.put("k", 1); return v; }
        case "ObjectFloatMap": { ObjectFloatMap<Object> v = new ObjectFloatMap<Object>(); v.put("k", 1.5f); return v; }
        case "ObjectSet": { ObjectSet<Object> v = new ObjectSet<Object>(); v.add(1); return v; }
        default: { IntSet v = new IntSet(); v.add(1); return v; }
        }
    }
    public void held(Object v) { log += v.getClass().getSimpleName() + v.toString().replace(".0", "") + ";"; }
    public void any(Object v) { log += v == null ? "null" : v instanceof Boolean ? "b" + v : v instanceof Number ? "n" + n(((Number)v).doubleValue()) : v instanceof String ? "s" + v : v.getClass().getSimpleName() + v; }
    public JsonValue.PrettyPrintSettings pretty() { JsonValue.PrettyPrintSettings s = new JsonValue.PrettyPrintSettings(); s.outputType = JsonWriter.OutputType.json; s.singleLineColumns = 12; s.wrapNumericArrays = true; return s; }
    public Json.Serializer serializer(String mark) {
        return new Json.Serializer() {
            @Override public void write(Json json, Object value, Class known) { json.writeValue((Object)(mark + (known == null) + n(((Vector2)value).x)), String.class); }
            @Override public Object read(Json json, JsonValue data, Class type) { return mark + (type == null) + data.toString().replace('\n', '|').replace("\t", ""); }
        };
    }
    public Json.Serializer readonly() { return new Json.ReadOnlySerializer() { @Override public Object read(Json json, JsonValue data, Class type) { return new Vector2(data.getFloat("x"), -1); } }; }
    public void one(JsonWriter w) { try { w.object().set("a", 1).pop(); } catch (IOException e) { throw new RuntimeException(e); } }
    public void numbers(Json j) {
        log += j.toJson(5) + j.toJson(12345678901L) + j.toJson(0.1f) + j.toJson(0.1) + j.toJson(true) + ";";
    }
    public void quoted(boolean writer, boolean quote) {
        if (!writer) { JsonString s = new JsonString(); s.setOutputType(JsonWriter.OutputType.json); s.setQuoteLongValues(quote); s.array().value(5).value(12345678901L).value(0.1).value(0.5f).pop(); s.setQuoteLongValues(!quote); s.object().set("a", 12345678901L).pop(); log += s; return; }
        try { StringWriter w = new StringWriter(); JsonWriter s = new JsonWriter(w); s.setOutputType(JsonWriter.OutputType.json); s.setQuoteLongValues(quote); s.array().value(5).value(12345678901L).value(0.1).value(0.5f).pop(); s.setQuoteLongValues(!quote); s.object().set("a", 12345678901L).pop(); log += w; } catch (IOException e) { throw new RuntimeException(e); }
    }
    public void links(String name) {
        JsonValue d = new JsonReader().parse("{a:1,b:[2,3],c:x}"), b = d.get("b");
        switch (name) {
        case "child": log += b.child().asInt() + "" + (d.child() == d.child) + (b.child().child() == null); break;
        case "last": log += b.last().asInt() + "" + (d.last() == d.last) + (b.last().last() == null); break;
        case "name": log += b.name() + d.name(); break;
        case "next": log += b.next().asString() + (d.next() == null); break;
        case "prev": log += b.prev().asString() + (d.prev() == null); break;
        case "parent": log += (b.parent() == d) + "" + (d.parent() == null); break;
        default: log += d.size() + "," + b.size() + "," + b.child.size();
        }
    }
    static class Toy {
        double size = 1; String label = "a"; Vector2 at = new Vector2(1, 2); Array<Object> parts = new Array<Object>(); int[] counts = {1, 2}; boolean on; Object next; String none;
    }
    static class Part implements Json.Serializable {
        int id = 1;
        public void write(Json json) { json.writeValue("no", id); json.writeField(this, "id"); }
        public void read(Json json, JsonValue data) { id = data.isObject() ? data.getInt("no") * 10 : data.isArray() ? data.size : -1; }
    }
    /** An object of the app: its fields, their defaults, and the ones it does not know. */
    public void toys(Json j) {
        j.addClassTag("toy", Toy.class); Toy t = new Toy(); log += j.toJson(t) + ";";
        t.size = 2.5; t.label = null; t.at.x = 0; t.counts = new int[] {3}; t.on = true; t.next = new Toy(); t.parts.add(new Vector2(3, 4)); log += j.toJson(t) + ";" + j.toJson(t,(Class)null) + ";";
        Toy r = j.fromJson(Toy.class, "{size:0.1,label:b,at:{y:7},counts:[4,5],on:true,next:{class:toy,label:deep},none:x}");
        log += r.size + r.label + n(r.at.x) + n(r.at.y) + r.counts.length + r.on + ((Toy)r.next).label + r.none + ";";
        j = new Json(); j.addClassTag("toy", Toy.class); j.setDeprecated(Toy.class, "label", true); j.setIgnoreDeprecated(true); log += j.toJson(t) + ";" + j.fromJson(Toy.class, "{label:b}").label;
        try { j.fromJson(Toy.class, "{size:2,odd:3}"); } catch (Exception e) { log += "!" + (e.getMessage().startsWith("Field not found: odd")); }
    }
    public void elements(Json j) {
        j.addClassTag("toy", Toy.class); j.setElementType(Toy.class, "parts", Vector2.class); Toy t = new Toy(); t.parts.add(new Vector2(3, 4)); log += j.toJson(t) + ";";
        Toy r = j.fromJson(Toy.class, "{parts:[{x:5},{}]}"); at((Vector2)r.parts.get(0)); log += r.parts.size;
    }
    public void broken(Json j, FileHandle f) {
        try { j.toJson(new Json.Serializable() { public void write(Json json) { throw new IllegalStateException("no"); } public void read(Json json, JsonValue data) {} }, Object.class, f); } catch (Exception e) { log += brief(e) + (j.getWriter() == null); }
    }
    public void serial(Json j, boolean write) {
        j.addClassTag("part", Part.class);
        if (write) { Part p = new Part(); p.id = 4; log += j.toJson(p) + j.toJson(p,(Class)null) + j.toJson(p, Object.class); Array<Part> all = new Array<Part>(); all.add(p); log += j.toJson(all) + j.toJson(all, Array.class, Part.class); return; }
        log += j.fromJson(Part.class, "{no:3}").id + "," + j.fromJson(Part.class, "[1,2,3]").id + "," + j.fromJson(Part.class, "hey").id + "," + ((Part)j.fromJson(null, "{class:part,no:5}")).id;
    }
    public String family(int i) { return new Class[] {Json.class, Json.Serializer.class, Json.ReadOnlySerializer.class, Json.Serializable.class}[i].getSimpleName(); }
}
"""

TS = r'''
class JsonToy { size=1; label:any="a"; at:any=new Vector2(1,2); parts:any=new FrameList<any>(); counts=[1,2]; on=false; next:any=null; none:any=null; }
class JsonPart {
    id=1;
    write(json:any):void { json.writeValue("no",this.id); json.writeField(this,"id"); }
    read(json:any,data:any):void { this.id=data.isObject() ? data.getInt("no")*10 : data.isArray() ? data.size : -1; }
}
const JSON_LISTS:any={Array:FrameList,SnapshotArray:JsonSnapshot,Queue:JsonQueue,ObjectMap:JsonMap,OrderedMap:JsonOrdered,ArrayMap:JsonSlots,IntMap:JsonInts,LongMap:JsonLongs,ObjectIntMap:JsonIntValues,ObjectFloatMap:JsonFloatValues,ObjectSet:JsonSet,IntSet:JsonIntSet};
export class ObjectTrace extends ParticleTrace {
    fault(e:any):string { return e.name==="SerializationException" ? this.clean(e.message).split("\n").join("|") : super.fault(e); }
    brief(e:any):string { const text=this.fault(e), at=text.indexOf("|Serialization trace"); return at<0 ? text : text.substring(0,at); }
    at(v:any):void { this.log+=v===null ? "none;" : this.n(v.x)+"/"+this.n(v.y)+";"; }
    text(o:any):string { return o.toString(); }
    same(a:any,b:any):boolean { return a===b; }
    tagged(j:any,tag:string):any { return j.getClass(tag); }
    noClass():any { return null; }
    nothing():any { return null; }
    texts(...all:string[]):any { return all; }
    letters(text:string):any { const out:number[]=[]; for(let i=0;i<text.length;i++) out.push(text.charCodeAt(i)); return out; }
    sink():any { const out:any={text:"",write:(t:any)=>{ out.text+=t; },flush:()=>{},close:()=>{}}; return out; }
    sunk(w:any):string { return w.text; }
    reader(text:string):any { let at=0; return {read:(data:any,offset:number,length:number)=>{ if(at>=text.length) return -1; let count=0; for(;count<length&&at<text.length;count++) data[offset+count]=text.charCodeAt(at++); return count; },close:()=>{}}; }
    stream(text:string):any { return this.reader(text); }
    folder():any { const f=this.file("dir",null); f.mkdirs(); return f; }
    some():any { const l:any=new FrameList<any>(); l.add(new Vector2(1,2)); l.add(new Vector2(0,Math.fround(0.1))); l.add(null); return l; }
    held(value:any):any {
        if(typeof value!=="string") {
            for(const name in JSON_LISTS) if(ClassReflection.getSimpleName(JSON_LISTS[name])===value.__gdxConcreteClass.split(".").pop()) { this.log+=name+value.toString().split(".0").join("")+";"; return null; }
        }
        const v:any=new JSON_LISTS[value]();
        switch(value) {
        case "Array": v.add(1); v.add("a"); break;
        case "SnapshotArray": case "ObjectSet": case "IntSet": v.add(1); break;
        case "Queue": v.addLast(1); v.addFirst("z"); break;
        case "ObjectMap": v.put("k",new Vector2(1,0)); break;
        case "OrderedMap": v.put("k",1); v.put(2,"x"); break;
        case "ArrayMap": v.put("k",1); v.put("m",2); break;
        case "IntMap": v.put(3,1); break;
        case "LongMap": v.put(4,1); break;
        case "ObjectFloatMap": v.put("k",1.5); break;
        default: v.put("k",1);
        }
        return v;
    }
    any(v:any):void { this.log+=v===null ? "null" : typeof v==="boolean" ? "b"+v : typeof v==="number" ? "n"+this.n(v) : typeof v==="string" ? "s"+v : (v.x!==undefined ? "Vector2" : "TextureWrap")+v.toString(); }
    pretty():any { const s:any=new JsonPretty(); s.outputType=OutputType.json; s.singleLineColumns=12; s.wrapNumericArrays=true; return s; }
    serializer(mark:string):any {
        return {write:(json:any,value:any,known:any)=>{ json.writeValue(mark+(known===null)+this.n(value.x),String); },read:(json:any,data:any,type:any)=>mark+(type===null)+data.toString().split("\n").join("|").split("\t").join("")};
    }
    readonly():any { const out:any=new ReadOnlySerializer(); out.read=(json:any,data:any)=>new Vector2(data.getFloat("x"),-1); return out; }
    one(w:any):void { w.object().set("a",1).pop(); }
    numbers(j:any):void { this.log+=j.toJson(5)+j.toJson(12345678901)+j.toJson(Math.fround(0.1))+j.toJson(0.1)+j.toJson(true)+";"; }
    quoted(writer:boolean,quote:boolean):void {
        const w=this.sink(), s:any=writer ? new JsonWriter(w) : new JsonString(); s.setOutputType(OutputType.json); s.setQuoteLongValues(quote); s.array().value(5).value(12345678901).value(0.1).value(0.5).pop(); s.setQuoteLongValues(!quote); s.object().set("a",12345678901).pop(); this.log+=writer ? w.text : s.toString();
    }
    links(name:string):void {
        const d:any=new JsonReader().parse("{a:1,b:[2,3],c:x}"), b=d.get("b");
        if(name==="child") this.log+=b.child.asInt()+""+(d.child===d.child)+(b.child.child===null);
        else if(name==="last") this.log+=b.last.asInt()+""+(d.last===d.last)+(b.last.last===null);
        else if(name==="name") this.log+=b.name+d.name;
        else if(name==="next") this.log+=b.next.asString()+(d.next===null);
        else if(name==="prev") this.log+=b.prev.asString()+(d.prev===null);
        else if(name==="parent") this.log+=(b.parent===d)+""+(d.parent===null);
        else this.log+=d.size+","+b.size+","+b.child.size;
    }
    toys(j:any):void {
        j.addClassTag("toy",JsonToy); const t=new JsonToy(); this.log+=j.toJson(t)+";";
        t.size=2.5; t.label=null; t.at.x=0; t.counts=[3]; t.on=true; t.next=new JsonToy(); t.parts.add(new Vector2(3,4)); this.log+=j.toJson(t)+";"+j.toJson(t,null)+";";
        const r=j.fromJson(JsonToy,"{size:0.1,label:b,at:{y:7},counts:[4,5],on:true,next:{class:toy,label:deep},none:x}");
        this.log+=r.size+r.label+this.n(r.at.x)+this.n(r.at.y)+r.counts.length+r.on+r.next.label+r.none+";";
        j=new Json(); j.addClassTag("toy",JsonToy); j.setDeprecated(JsonToy,"label",true); j.setIgnoreDeprecated(true); this.log+=j.toJson(t)+";"+j.fromJson(JsonToy,"{label:b}").label;
        try { j.fromJson(JsonToy,"{size:2,odd:3}"); } catch(e:any) { this.log+="!"+e.message.startsWith("Field not found: odd"); }
    }
    elements(j:any):void {
        j.addClassTag("toy",JsonToy); j.setElementType(JsonToy,"parts",Vector2); const t=new JsonToy(); t.parts.add(new Vector2(3,4)); this.log+=j.toJson(t)+";";
        const r=j.fromJson(JsonToy,"{parts:[{x:5},{}]}"); this.at(r.parts.get(0)); this.log+=r.parts.size;
    }
    broken(j:any,f:any):void { try { j.toJson({write:()=>{ throw {name:"IllegalStateException",message:"no"}; },read:()=>{}},Object,f); } catch(e:any) { this.log+=this.brief(e)+(j.getWriter()===null); } }
    serial(j:any,write:boolean):void {
        j.addClassTag("part",JsonPart);
        if(write) { const p=new JsonPart(); p.id=4; this.log+=j.toJson(p)+j.toJson(p,null)+j.toJson(p,Object); const all:any=new FrameList<any>(); all.add(p); this.log+=j.toJson(all)+j.toJson(all,FrameList,JsonPart); return; }
        this.log+=j.fromJson(JsonPart,"{no:3}").id+","+j.fromJson(JsonPart,"[1,2,3]").id+","+j.fromJson(JsonPart,"hey").id+","+j.fromJson(null,"{class:part,no:5}").id;
    }
    family(i:number):string { return ClassReflection.getSimpleName(([Json,Serializer,ReadOnlySerializer,Serializable] as any[])[i]); }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture/ObjectTrace.java').write_text(JAVA)
    M = f'"{ROOT}/modules/gdx/'
    trace = directory/'gl-trace.ts'
    head = (f'import {{Json, Serializer, ReadOnlySerializer, Serializable}} from {M}json.c";\nimport {{Vector2}} from {M}gdx.c";\n'
            f'import {{SnapshotArray as JsonSnapshot, Queue as JsonQueue, ObjectMap as JsonMap, OrderedMap as JsonOrdered, ArrayMap as JsonSlots, IntMap as JsonInts, LongMap as JsonLongs, ObjectIntMap as JsonIntValues, ObjectFloatMap as JsonFloatValues, ObjectSet as JsonSet, IntSet as JsonIntSet}} from {M}collections.c";\n'
            f'import {{OutputType}} from {M}contracts.c";\nimport {{JsonReader, JsonWriter, JsonString, PrettyPrintSettings as JsonPretty}} from {M}records.c";\n')
    trace.write_text(head+trace.read_text()+TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.ObjectTrace gl-trace.ts\n')
    return f'import probes.ObjectTrace;\nimport {JSON};\n', f'import {{ObjectTrace}} from "./gl-trace.ts";\nimport {{Json}} from {M}json.c";\n'
