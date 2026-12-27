"""Check externally reordered keys, canonical replacements and live projections."""
import re

PACKAGE = 'com.badlogic.gdx.utils.'
OBJECT = PACKAGE + 'ObjectMap'
MAP = PACKAGE + 'OrderedMap'
SET = PACKAGE + 'OrderedSet'
NAMES = ('ObjectMap', 'ObjectSet', 'Array', 'OrderedSet', 'OrderedMap',
         'OrderedMap.OrderedMapEntries', 'OrderedMap.OrderedMapKeys',
         'OrderedMap.OrderedMapValues', 'OrderedSet.OrderedSetIterator')


def fixtures():
    for owner in (MAP, SET):
        is_map = owner == MAP
        name = owner.split('.')[-1]
        generic = '<String, String>' if is_map else '<String>'
        ctor = f'new {name}{generic}'
        start = f'var a = {ctor}(); '
        adds = ('a.put("r", "first"); a.put("b", null); a.put("g", "last"); ' if is_map else
                'a.add("r"); a.add("b"); a.add("g"); ')
        base = start + adds
        view = 'orderedKeys' if is_map else 'orderedItems'
        reverse = f'a.{view}().reverse(); '
        observe = 'return a.toString();'
        yield owner, '<init>()', start + observe
        for signature, args in (('int', '0'), ('int', '-1'), ('int,float', '1, 0.4f'), ('int,float', '2, 1f')):
            yield owner, f'<init>({signature})', (
                f'try {{ var a = {ctor}({args}); ' + adds + observe + ' } catch (Exception e) { return "invalid"; }')
        yield owner, f'<init>({owner})', base + reverse + f'var b = {ctor}(a); a.clear(); return b.toString();'
        yield owner, f'{view}()', base + reverse + observe
        yield owner, f'{view}()', base + f'var v = a.{view}(); a.remove("b"); return v.toString();'
        yield owner, 'clear()', base + f'var v = a.{view}(); a.clear(); ' + adds + 'return v.toString();'
        for state in (base, base + reverse):
            for index in (-1, 0, 1, 2, 3):
                yield owner, 'removeIndex(int)', state + (
                    f'try {{ var item = a.removeIndex({index}); return "" + item + a.toString(); }} '
                    'catch (Exception e) { return "invalid"; }')
                for key in ('"r"', '"new"'):
                    yield owner, 'alterIndex(int,java.lang.Object)', state + (
                        f'var changed = a.alterIndex({index}, {key}); return "" + changed + a.toString();')
            for key in ('"b"', '"absent"', '"r"'):
                yield owner, 'remove(java.lang.Object)', state + (
                    f'var old = a.remove({key}); return "" + old + a.toString();')
                for replacement in ('"r"', '"new"'):
                    yield owner, 'alter(java.lang.Object,java.lang.Object)', state + (
                        f'var changed = a.alter({key}, {replacement}); return "" + changed + a.toString();')
                if is_map:
                    for method in ('put', 'putMissing'):
                        yield MAP, f'{method}(java.lang.Object,java.lang.Object)', state + (
                            f'var old = a.{method}({key}, "value"); return "" + old + a.toString();')
                else:
                    yield SET, 'add(java.lang.Object)', state + (
                        f'var changed = a.add({key}); return "" + changed + a.toString();')
                    for index in (0, 1, 2):
                        yield SET, 'add(java.lang.Object,int)', state + (
                            f'var changed = a.add({key}, {index}); return "" + changed + a.toString();')
            if is_map:
                yield MAP, f'putAll({MAP})', state + (
                    f'var b = {ctor}(); b.put("b", "blue"); b.put("extra", "!"); b.putAll(a); return b.toString();')
                yield OBJECT, 'toString()', state + observe
                yield OBJECT, 'toString(java.lang.String)', state + 'return a.toString(" / ");'
            else:
                yield SET, f'addAll({SET})', state + (
                    f'var b = {ctor}(); b.add("b"); b.add("extra"); b.addAll(a); return b.toString();')
                for method in ('toString', 'first', 'hashCode'):
                    yield SET, method + '()', state + f'return a.{method}();'
                yield SET, 'toString(java.lang.String)', state + 'return a.toString(" / ");'
                yield SET, 'equals(java.lang.Object)', state + 'return a.equals(ObjectSet.with(new String[]{"b", "g", "r"}));'
                yield SET, 'equals(java.lang.Object)', state + 'return a.equals(OrderedSet.with(new String[]{"r", "b", "z"}));'
        projections = (('entries', 'OrderedMapEntries'), ('values', 'OrderedMapValues'),
                       ('keys', 'OrderedMapKeys')) if is_map else (('iterator', 'OrderedSetIterator'),)
        for method, cls in projections:
            iterator = owner + '$' + cls
            typ = '<String, String>' if method == 'entries' else '<String>'
            init = f'var i = a.{method}(); '
            value = 'i.next().toString()' if method == 'entries' else 'i.next()'
            yield iterator, f'<init>({owner})', base + f'var i = new {cls}{typ}(a); a.{method}(); return {value};'
            yield owner, method + '()', base + reverse + init + f'return {value};'
            yield owner, method + '()', base + init + f'a.{method}(); return a.{method}() == i;'
            yield iterator, 'next()', base + init + reverse + f'return {value};'
            yield iterator, 'next()', base + init + f'a.{method}(); try {{ i.next(); return false; }} catch (Exception e) {{ return true; }}'
            yield iterator, 'reset()', base + init + 'i.next(); i.remove(); i.reset(); ' + f'return {value};'
            for count in (1, 2, 3):
                consumed = base + init + 'i.next(); ' * count
                yield iterator, 'remove()', consumed + 'i.remove(); return a.toString();'
                yield iterator, 'remove()', consumed + f'i.remove(); return i.hasNext() ? {value} : "end";'
                if method != 'entries':
                    yield iterator, 'toArray()', consumed + 'return i.toArray().toString();'
                    yield iterator, f'toArray({PACKAGE}Array)', consumed + (
                        'var out = new Array<String>(); out.add("prior"); var result = i.toArray(out); '
                        'return result == out && !i.hasNext() ? out.toString() : "invalid";')
            if method in ('entries', 'values'):
                yield iterator, 'next()', base + init + f'a.put("r", "updated"); return {value};'
            if method == 'entries':
                yield MAP, 'iterator()', base + 'var i = a.iterator(); var e = i.next(); return i.next() == e;'
    yield SET, 'with(java.lang.Object[])', 'return OrderedSet.with(new String[]{"b", "r", "b", "g"}).toString();'
    for add in ('', 'a.put("key", null); ', 'a.put("key", "value"); '):
        state = 'var a = new ObjectMap<String, String>(); ' + add
        yield OBJECT, 'toString()', state + 'return a.toString();'
        yield OBJECT, 'toString(java.lang.String)', state + 'return "|" + a.toString("+");'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object orderedCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body)
            body = re.sub(r'new String\[\]\{(.*?)\}', r'[\1]', body)
            body = body.replace('new Array<', 'new GdxArray<').replace('<String, String>', '<string, string>')
            body = body.replace('<String>', '<string>').replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)')
            yield f'function orderedCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'orderedCase{i}()'
