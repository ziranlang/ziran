"""JsonValue scalar conversions, linked trees and mutable child iterators."""
import re

OWNER = 'com.badlogic.gdx.utils.JsonValue'
TYPE = OWNER + '$ValueType'
ITER = OWNER + '$JsonIterator'
OUTPUT = 'com.badlogic.gdx.utils.JsonWriter$OutputType'
STRING = 'java.lang.String'
IMPORTS = [(OWNER, 'records.c'), (TYPE.replace('$', '.'), 'contracts.c'), (OUTPUT.replace('$', '.'), 'contracts.c'),
           (OWNER+'.PrettyPrintSettings','records.c')]
OBJECT = 'var root = new JsonValue(ValueType.object); '
ARRAY = 'var list = new JsonValue(ValueType.array); '
TREE = (OBJECT + ARRAY + 'root.addChild("items",list); list.addChild(new JsonValue(10)); '
        'list.addChild(new JsonValue(20)); list.addChild(new JsonValue(30)); ')


def observe(expr, kind):
    if kind == 'Boolean':
        return f'return {expr} ? 1 : 0;'
    if kind == 'Char':
        return f'return (int){expr};'
    return f'return {expr};'


def attempt(body):
    return 'try { ' + body + ' } catch (Exception ex) { return "error"; }'


def scalar_cases():
    for key in ('object', 'array', 'stringValue', 'doubleValue', 'longValue', 'booleanValue', 'nullValue'):
        setup = f'var v = new JsonValue(ValueType.{key}); '
        yield f'<init>({TYPE})', setup + 'return v.type().ordinal();'
        for name in ('Object', 'Array', 'String', 'Double', 'Long', 'Boolean', 'Null', 'Number', 'Value'):
            yield f'is{name}()', setup + f'return v.is{name}() ? 1 : 0;'
        yield f'setType({TYPE})', 'var v = new JsonValue(3); ' + f'v.setType(ValueType.{key}); return v.type().ordinal();'
    yield f'setType({TYPE})', attempt('var v = new JsonValue(1); v.setType(null); return 1;')
    for typ, value in [(STRING, '"text"'), ('boolean','false'), ('boolean','true'), ('long','-193'),
                       ('double','4.75'), ('long,' + STRING,'42,"0042"'), ('double,' + STRING,'1.25,"1.2500"')]:
        new = f'var v = new JsonValue({value}); '
        for check in ('v.type().ordinal()', 'v.asString()'):
            yield f'<init>({typ})', new + f'return {check};'
            if typ not in ('long', 'double'):
                yield f'set({typ})', f'var v = new JsonValue(13); v.set({value}); return {check};'
        yield 'type()', new + 'return v.type().ordinal();'
        yield 'setNull()', new + 'v.setNull(); return v.isNull() && v.asString() == null ? 1 : 0;'
        yield f'set({OWNER})', new + 'var d = new JsonValue(7); d.set(v); v.setNull(); return d.asString();'
    for value in ('"Hello"', '"hello"', 'null'):
        yield f'equalsString({STRING})', f'return new JsonValue("Hello").equalsString({value}) ? 1 : 0;'
        yield f'nameEquals({STRING})', OBJECT + f'root.setName("Hello"); return root.nameEquals({value}) ? 1 : 0;'
    for kind, default in [('String','"empty"'), ('Double','1.5'), ('Float','0.25f'), ('Long','-2'), ('Int','3'),
                          ('Boolean','true'), ('Byte','(byte)9'), ('Short','(short)17'), ('Char',"'Z'")]:
        for val in ('"-42"','"tRuE"','""','"+7"','" 0.5f "','"300"','"12x"','0','-129','65537','3.25','true','false','ValueType.array','ValueType.nullValue'):
            yield f'as{kind}()', attempt(observe(f'new JsonValue({val}).as{kind}()', kind))
        state = OBJECT + 'root.addChild("a",new JsonValue("45")); '
        for typ, keys in [(STRING, ['"a"', '"b"']), ('int', ['0','3'])]:
            for key in keys:
                yield f'get{kind}({typ})', state + attempt(observe(f'root.get{kind}({key})', kind))
        for val in ('"1"','ValueType.object','ValueType.nullValue',None):
            add = '' if val is None else f'root.addChild("a",new JsonValue({val})); '
            sig = STRING if kind == 'String' else kind.lower()
            yield f'get{kind}({STRING},{sig})', OBJECT + add + observe(f'root.get{kind}("a",{default})', kind)
        values = ('"12"', '0', '3.25', '-17', 'true')
        state = ARRAY + ''.join(f'list.addChild(new JsonValue({v})); ' for v in values)
        for i in range(len(values)):
            yield f'as{kind}Array()', state + observe(f'list.as{kind}Array()[{i}]', kind)
        for prefix in (OBJECT, OBJECT + 'root.setType(ValueType.array); root.addChild(new JsonValue(ValueType.object)); '):
            yield f'as{kind}Array()', prefix + attempt(f'return root.as{kind}Array().length;')


def tree_cases():
    for check in ('list.size','list.child.asInt()','list.last.asInt()','list.child.next.asInt()',
                  'list.last.prev.asInt()', 'list.parent == root ? 1 : 0'):
        yield f'addChild({OWNER})', TREE + f'return {check};'
        yield f'addChildFirst({OWNER})', TREE + f'list.addChildFirst(new JsonValue(5)); return {check};'
    for field, check in [('size', 'list.size'), ('child','list.child.asInt()'), ('last','list.last.asInt()'),
                         ('next','list.child.next.asInt()'), ('prev','list.last.prev.asInt()'),
                         ('name','list.name'), ('parent','list.parent == root ? 1 : 0')]:
        yield field, TREE + f'return {check};'
    for method in ('isEmpty','notEmpty'):
        for start in (ARRAY,TREE):
            yield method+'()', start + f'return list.{method}() ? 1 : 0;'
    for key in ('items', 'ITEMS', 'x'):
        for method in ('get', 'getIgnoreCase', 'getChild'):
            yield f'{method}({STRING})', TREE + f'var child = root.{method}("{key}"); return child == null ? -1 : child.size;'
        for method in ('has','hasChild'):
            yield f'{method}({STRING})', TREE + f'return root.{method}("{key}") ? 1 : 0;'
        yield f'require({STRING})', TREE + attempt(f'return root.require("{key}").size;')
    for i in (-1,0,1,2,3):
        yield 'get(int)', TREE + f'var child = list.get({i}); return child == null ? -1 : child.asInt();'
        yield 'require(int)', TREE + attempt(f'return list.require({i}).asInt();')
        for name in ('list.size','list.child.asInt()','list.last.asInt()','list.child.next.asInt()'):
            yield 'remove(int)', TREE + f'list.remove({i}); return {name};'
    for key in ('items','other'):
        yield f'remove({STRING})', TREE + f'root.remove("{key}"); return root.size;'
    for edit in ('remove()', 'replace(new JsonValue(99))'):
        for i in range(3):
            start = TREE + f'var v = list.require({i}); v.{edit}; '
            for check in ('v.parent == null ? 1 : 0', 'list.child.asInt()', 'list.last.prev.asInt()', 'list.size'):
                yield edit if edit == 'remove()' else f'replace({OWNER})', start + f'return {check};'
    yield 'remove()', OBJECT + attempt('root.remove(); return 1;')
    for method in ('addChild','setChild'):
        yield f'{method}({OWNER})', OBJECT + attempt(f'root.{method}(new JsonValue(5)); return 1;')
        for field in ('items','new'):
            for check in ('root.size', 'root.last.name', 'list.parent == null ? 1 : 0'):
                yield f'{method}({STRING},{OWNER})', TREE + f'root.{method}("{field}",new JsonValue(8)); return {check};'
                yield f'{method}({OWNER})', TREE + f'var d = new JsonValue(8); d.setName("{field}"); root.{method}(d); return {check};'
    yield f'setName({STRING})', TREE + 'list.setName("x"); return root.has("x") ? 1 : 0;'
    for link in ('Next','Prev'):
        yield f'set{link}({OWNER})', TREE + f'root.set{link}(list); return root.{link.lower()} == list ? 1 : 0;'
    for check in ('copy.child.parent == copy ? 1 : 0','copy.child.last.asInt()', 'copy.child.child.next.asInt()', 'copy.child.size'):
        yield f'<init>({OWNER})', TREE + 'var copy = new JsonValue(root); list.last.setNull(); list.remove(1); ' + f'return {check};'
    for path in ('root', 'list', 'list.last', 'list.child.next'):
        yield 'trace()', TREE + f'list.setName("a.b"); return {path}.trace();'
    for mode in ('json','minimal','javascript'):
        state = TREE + 'root.addChild("a b", new JsonValue("hi")); list.addChild(new JsonValue(true)); list.addChild(new JsonValue(ValueType.nullValue)); '
        yield f'toJson({OUTPUT})', state + f'return root.toJson(OutputType.{mode});'


def pretty_cases():
    clean = '.replaceAll("\\n","|").replaceAll("\\t","_")'
    flat = OBJECT+'root.addChild("a b",new JsonValue("two words")); root.addChild("bool",new JsonValue(true)); '
    nested = TREE+'var child=new JsonValue(ValueType.object); child.addChild("name",new JsonValue("α")); list.addChild(child); '
    for setup,item in [(nested,'root'),(OBJECT,'root'),(ARRAY,'list'),(TREE,'root'),(TREE,'list'),(flat,'root'),
                       (TREE+'list.addChild(new JsonValue("alpha")); ','list'),
                       (TREE+'root.addChild("null",new JsonValue(ValueType.nullValue)); ','root')]:
        yield 'toString()',setup+f'var s={item}.toString(); return s==null ? "null" : s{clean};'
        for mode in ('minimal','json','javascript'):
            for width in (0,12,80):
                yield f'prettyPrint({OUTPUT},int)',setup+f'return {item}.prettyPrint(OutputType.{mode},{width}){clean};'
                for wrap in ('false','true'):
                    settings = f'var options=new PrettyPrintSettings(); options.outputType=OutputType.{mode}; options.singleLineColumns={width}; options.wrapNumericArrays={wrap}; '
                    yield f'prettyPrint({OWNER}$PrettyPrintSettings)',setup+settings+f'return {item}.prettyPrint(options){clean};'
    for value in ('ValueType.nullValue','12','-2.5','true','"a b"'):
        for name in ('','v.setName("node"); '):
            yield 'toString()',f'var v=new JsonValue({value}); '+name+'return v.toString();'


def fixtures():
    for sig, body in (*scalar_cases(), *tree_cases()):
        yield OWNER, sig, body
    for name in ('items','missing'):
        yield OWNER, f'iterator({STRING})', TREE + f'return root.iterator("{name}").hasNext() ? 1 : 0;'
    new = TREE + 'var it = list.iterator(); '
    yield OWNER, 'iterator()', new + 'return it.next().asInt();'
    yield ITER, 'iterator()', new + 'return it.iterator() == it ? 1 : 0;'
    yield ITER, 'remove()', new + 'it.next(); it.remove(); return list.child.asInt();'
    yield ITER, 'remove()', new + attempt('it.remove(); return 0;')
    for i in range(4):
        state = new + 'it.next(); ' * i
        yield ITER, 'hasNext()', state + 'return it.hasNext() ? 1 : 0;'
        yield ITER, 'next()', state + attempt('return it.next().asInt();')
    for sig,body in pretty_cases():
        yield OWNER,sig,body


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'jsonCase{i}()'



def checked_links(body):
    # Keep nullable links explicit in both clients, including nested traversals.
    index = 0
    while match := re.search(r'\b(\w+\.(?:child|last|next|prev|parent))\.', body):
        start = body.rfind('; ', 0, match.start()) + 2
        name = f'link{index}'
        guard = f'var {name} = {match[1]}; if ({name} == null) return -999; '
        body = body[:start] + guard + body[start:match.start()] + name + '.' + body[match.end():]
        index += 1
    return body


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        body = checked_links(body)
        if language == 'java':
            yield f'static Object jsonCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f(?=,|\))|\((?:byte|short|int)\)', '', body).replace("'Z'", '90')
            body = body.replace('var ', 'const ').replace('catch (Exception ex)', 'catch (ex)')
            body = re.sub(r'\.replaceAll\(("\\[nt]"),("[|_]")\)', r'.split(\1).join(\2)', body)
            yield f'function jsonCase{i}() {{ {body} }}\n'
