"""Parallel key and value buffers, duplicate lookup, ordered edits and live cursors."""

PACKAGE = 'com.badlogic.gdx.utils.'
OWNER = PACKAGE + 'ArrayMap'
OBJECT = 'java.lang.Object'
NAMES = ('ArrayMap', 'Array', 'ArrayMap.Entries', 'ArrayMap.Values')


def fixtures():
    construct = 'new ArrayMap<Object, Object>'
    state = 'return a.toString();'
    sizes = 'return ""+a.size+":"+a.keys.length+":"+a.values.length+":"+a.ordered;'
    yield OWNER, '<init>(int)', f'try {{ {construct}(-1); return false; }} catch (Exception e) {{ return true; }}'
    for signature, args in (('', ''), ('int', '0'), ('int', '11')):
        yield OWNER, f'<init>({signature})', f'var a = {construct}({args}); ' + sizes
    for ordered in ('true', 'false'):
        init = f'var a = {construct}({ordered}, 2); '
        base = init + 'a.put("a","one"); a.put(null,"two"); a.put("c",null); '
        duplicate = base + 'a.insert(3,"a","last"); '
        yield OWNER, '<init>(boolean,int)', init + sizes
        yield OWNER, f'<init>({OWNER})', base + f'var b = {construct}(a); a.keys[0]="other"; a.clear(); return b.toString()+b.keys.length+b.ordered;'
        yield OWNER, 'size', base + 'a.size=2; ' + state
        yield OWNER, 'ordered', base + 'a.ordered=!a.ordered; a.removeIndex(0); ' + state
        yield OWNER, 'keys', base + 'a.keys[0]="x"; return a.get("x");'
        yield OWNER, 'values', base + 'a.values[0]="y"; return a.get("a");'
        yield OWNER, 'reverse()', duplicate + 'a.reverse(); ' + state
        yield OWNER, 'clear()', base + 'a.clear(); return ""+a.keys[0]+a.values[1]+a.size;'
        yield OWNER, 'shrink()', base + 'a.shrink(); ' + sizes
        for count in (0, 2, 17):
            yield OWNER, 'ensureCapacity(int)', base + f'a.ensureCapacity({count}); ' + sizes
            yield OWNER, 'clear(int)', base + f'a.clear({count}); ' + sizes
            yield OWNER, 'truncate(int)', base + f'a.truncate({count}); return a.toString()+a.keys[2]+a.values[1];'
        yield OWNER, 'clear(int)', base + 'a.clear(2); return ""+a.keys[0]+a.values[1]+a.size;'
        for method in ('ensureCapacity', 'truncate'):
            yield OWNER, method+'(int)', base + f'try {{ a.{method}(-1); return "ok"; }} catch (Exception e) {{ {state} }}'
        for seed in (0, 1, 42):
            yield OWNER, 'shuffle()', duplicate + f'MathUtils.random.setSeed({seed}); a.shuffle(); return a.toString()+MathUtils.random.nextInt();'
        for start in (init, duplicate):
            for method in ('isEmpty', 'notEmpty', 'hashCode', 'toString'):
                yield OWNER, method + '()', start + f'return a.{method}();'
            for method in ('firstKey', 'firstValue', 'peekKey', 'peekValue'):
                yield OWNER, method + '()', start + f'try {{ return a.{method}(); }} catch (Exception e) {{ return "empty"; }}'
        for key in ('"a"', 'null', '"new"'):
            for method in ('containsKey', 'indexOfKey', 'get'):
                yield OWNER, f'{method}({OBJECT})', duplicate + f'return a.{method}({key});'
            yield OWNER, f'get({OBJECT},{OBJECT})', duplicate + f'return a.get({key},"missing");'
            yield OWNER, f'removeKey({OBJECT})', duplicate + f'var v=a.removeKey({key}); return ""+v+a.toString();'
            for method in ('put', 'putMissing'):
                yield OWNER, f'{method}({OBJECT},{OBJECT})', duplicate + f'var v=a.{method}({key},"edit"); return ""+v+a.toString();'
            yield OWNER, f'put({OBJECT},{OBJECT},int)', duplicate + f'var i=a.put({key},"edit",1); return ""+i+a.toString();'
        for idx in (-1, 0, 1, 2, 3, 4):
            for method, types, args in [('getKeyAt','', ''), ('getValueAt','', ''), ('removeIndex','', ''),
                                        ('setKey',','+OBJECT, ',"k"'), ('setValue',','+OBJECT, ',"v"'),
                                        ('insert',f',{OBJECT},{OBJECT}', ',"a","again"')]:
                call = f'a.{method}({idx}{args}); '
                action = 'return ' + call if method.startswith('get') else call + state
                yield OWNER, f'{method}(int{types})', base + 'try { ' + action + '} catch (Exception e) { return "invalid"+a.size; }'
        other = base + f'var b={construct}(); b.put("a","tail"); b.put(null,null); '
        yield OWNER, f'putAll({OWNER})', other + 'a.putAll(b); ' + state
        yield OWNER, f'putAll({OWNER})', base + 'a.putAll(a); ' + state
        for offset, length in [(0, 1), (1, 1), (0, 2), (1, 2)]:
            yield OWNER, f'putAll({OWNER},int,int)', other + f'try {{ a.putAll(b,{offset},{length}); {state} }} catch (Exception e) {{ return "invalid"+a.size; }}'
        for identity in ('true', 'false'):
            points = init + 'var p=new GridPoint2(2,3); a.put("a",p); a.put("b",null); a.put("c",p); '
            for value in ('null','p','new GridPoint2(2,3)','new GridPoint2(3,4)'):
                for method in ('containsValue', 'getKey', 'indexOfValue', 'removeValue'):
                    yield OWNER, f'{method}({OBJECT},boolean)', points + f'var v=a.{method}({value},{identity}); return ""+v+":"+a.size;'
        for method in ('equals', 'equalsIdentity'):
            for value in ('p', 'new GridPoint2(2,3)', 'null'):
                yield OWNER, f'{method}({OBJECT})', points + f'var b={construct}(a); b.reverse(); b.setValue(0,{value}); return a.{method}(b);'
            yield OWNER, f'{method}({OBJECT})', base + f'var b={construct}(a); b.setKey(2,"absent"); return a.{method}(b);'
        for field in ('keys', 'values'):
            yield OWNER, field+'()', base + f'var i=a.{field}(); a.{field}[0]="new"; return i.next()+":"+i.hasNext();'
            yield OWNER, field+'()', base + f'var i=a.{field}(); a.{field}(); return i==a.{field}();'
        yield OWNER, 'entries()', base + 'var i=a.entries(); a.entries(); return a.entries()==i;'
        yield OWNER, 'iterator()', base + 'var i=a.iterator(); var e=i.next(); return i.next()==e;'
        for name in ('Keys', 'Values', 'Entries'):
            cls = OWNER + '$' + name
            typ = '<Object, Object>' if name == 'Entries' else '<Object>'
            cursor = base + f'var i=new {name}{typ}(a); '
            advance = 'i.next().toString()' if name == 'Entries' else 'i.next()'
            yield cls, f'<init>({OWNER})', cursor + f'return {advance};'
            yield cls, 'next()', cursor + 'i.next(); i.next(); i.next(); try { i.next(); return false; } catch (Exception e) { return true; }'
            yield cls, 'iterator()', cursor + 'return i.iterator()==i;'
            yield cls, 'reset()', cursor + 'i.next(); i.reset(); ' + f'return {advance};'
            yield cls, 'next()', cursor + 'a.reverse(); ' + f'return {advance};'
            for count in range(4):
                used = cursor + 'i.next(); ' * count
                yield cls, 'hasNext()', used + 'return i.hasNext();'
                if count:
                    yield cls, 'remove()', used + 'i.remove(); return a.toString()+i.hasNext();'
                if name != 'Entries':
                    yield cls, 'toArray()', used + 'return i.toArray().toString()+i.hasNext();'
                    yield cls, f'toArray({PACKAGE}Array)', used + 'var out=new Array<Object>(); out.add("x"); return i.toArray(out)==out ? out.toString() : "invalid";'
        yield OWNER+'$Entries', 'next()', base + 'var i=a.entries(); a.iterator(); try { i.next(); return false; } catch (Exception e) { return true; }'

    node = 'com.badlogic.gdx.graphics.g3d.model.data.ModelNodePart'
    bones = ('var part=new ModelNodePart(); var bones=new ArrayMap<String, Matrix4>(); '
             'part.bones=bones; var pose=new Matrix4(); bones.put("arm",pose); ')
    yield node, 'bones', bones + 'pose.setToTranslation(2,3,4); return part.bones.get("arm").val[13];'
    yield node, 'bones', bones + 'part.bones.removeKey("arm"); return bones.size;'
    yield node, 'bones', bones + 'return part.bones.getValueAt(0)==pose;'


def helpers(language):
    for index, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            body = body.replace('new Keys<Object>(a)', 'ArrayMapCursors.keys(a)')
            yield f'static Object arrayMapCase{index}() {{ {body} }}\n'
        else:
            body = body.replace('.keys()', '.keyIterator()').replace('.values()', '.valueIterator()')
            body = body.replace('new Array<', 'new GdxArray<').replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)')
            body = body.replace('<Object, Object>', '<any, any>').replace('<Object>', '<any>')
            body = body.replace('new Keys<any>', 'new ArrayMapKeys<any>').replace('<String, Matrix4>', '<string, Matrix4>')
            yield f'function arrayMapCase{index}(): any {{ {body} }}\n'


def cases():
    for index, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'arrayMapCase{index}()'


def java_import(directory):
    # Input.Keys is already in scope in the aggregate program. Use a separate
    # Java compilation unit so both nested classes have ordinary imports.
    path = directory / 'probes/ArrayMapCursors.java'
    path.parent.mkdir(exist_ok=True)
    path.write_text("""package probes;
import com.badlogic.gdx.utils.ArrayMap;
import com.badlogic.gdx.utils.ArrayMap.Keys;
public class ArrayMapCursors {
    public static Keys<Object> keys(ArrayMap<Object, Object> a) {
        return new Keys<Object>(a);
    }
}
""")
    return 'import probes.ArrayMapCursors;\n'
