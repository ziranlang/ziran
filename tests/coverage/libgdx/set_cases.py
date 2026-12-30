"""Compare unordered membership, canonical objects and primitive set cursors."""
import re

PACKAGE = 'com.badlogic.gdx.utils.'
LONG = PACKAGE + 'LongSet'


def fixtures():
    for name, scalar, array, keys in (
        ('ObjectSet', 'java.lang.Object', 'Array', ('"red"', '"blue"', '"gold"', '"green"')),
        ('IntSet', 'int', 'IntArray', ('-3', '0', '2147483647', '11')),
        ('LongSet', 'long', 'LongArray', ('-4294967297L', '0L', '9007199254740991L', '4294967297L')),
    ):
        owner = PACKAGE + name
        cursor = name + 'Iterator'
        it = owner + '$' + cursor
        obj = name == 'ObjectSet'
        generic = '<String>' if obj else ''
        ctor = 'new ' + name + generic
        empty = f'var a = {ctor}(); '
        x, y, z, w = keys
        first = empty + f'a.add({x}); '
        full = first + f'a.add({y}); a.add({z}); a.add({x}); '
        raw = 'new ' + ('String' if obj else scalar) + '[]{' + ', '.join((x, y, z, x)) + '}'
        typed = f'new {array}{generic}({raw})'
        check = f'return "" + a.size + a.contains({x}) + a.contains({y}) + a.contains({z});'
        yield owner, '<init>()', empty + 'return a.size;'
        for sig, args in (('int', '0'), ('int', '-1'), ('int', '2'), ('int,float', '1, 0.5f'),
                          ('int,float', '1, 0f'), ('int,float', '1, 1f'), ('int,float', '-1, 0.8f')):
            yield owner, f'<init>({sig})', (
                f'try {{ var a = {ctor}({args}); a.add({x}); return a.first(); }} '
                'catch (Exception e) { return "error"; }')
        yield owner, f'<init>({owner})', full + f'var b = {ctor}(a); a.clear(); return b.size;'
        yield owner, f'with({scalar}[])', f'var a = {name}.with({raw}); ' + check
        for state in (empty, first, full, full + f'a.remove({x}); '):
            yield owner, 'size', state + 'return a.size;'
            for method in ('isEmpty', 'notEmpty', 'hashCode'):
                yield owner, method + '()', state + f'return a.{method}();'
            yield owner, 'clear()', state + f'a.clear(); a.add({w}); return a.first();'
            yield owner, 'first()', state + (
                'try { return a.contains(a.first()); } catch (Exception e) { return "empty"; }')
            for value in keys:
                for method in ('contains', 'add', 'remove'):
                    yield owner, f'{method}({scalar})', state + (
                        f'var result = a.{method}({value}); return "" + result + a.size + a.contains({value});')
                if obj:
                    yield owner, 'get(java.lang.Object)', state + f'return "|" + a.get({value});'
            for other in ('null', 'a', f'{ctor}(a)', f'{name}.with({raw})'):
                yield owner, 'equals(java.lang.Object)', state + f'return a.equals({other});'
            yield owner, 'iterator()', state + 'return a.iterator().toArray().size;'
            yield it, 'toArray()', state + 'var b = a.iterator().toArray(); b.sort(); return b.toString();'
            yield it, 'hasNext()' if obj else 'hasNext', state + (
                'return a.iterator().hasNext' + ('();' if obj else ';'))
        if obj:
            start = first + 'var i=a.iterator(); '
            yield it, 'hasNext', empty + 'return a.iterator().hasNext;'
            yield it, 'hasNext', start + 'var before=i.hasNext; i.next(); return ""+before+i.hasNext;'
            yield it, 'hasNext', start + 'i.hasNext=false; return i.hasNext();'
            yield it, 'hasNext', start + 'i.next(); i.reset(); return i.hasNext;'
        for state in (empty, first):
            yield owner, 'toString()', state + 'return a.toString();'
            if obj:
                yield owner, 'toString(java.lang.String)', state + 'return "|" + a.toString(";");'
        if not obj:
            yield owner, 'first()', full + 'return a.first();'
            yield owner, 'toString()', first + f'a.add({y}); return a.toString();'
            yield it, 'next()', full + 'return a.iterator().next();'
        for kind, source in ((scalar + '[]', raw), (PACKAGE + array, typed), (owner, f'{name}.with({raw})')):
            for extra, args in (('', ''), (',int,int', ', 1, 2'), (',int,int', ', 2, 0')):
                if kind == owner and extra:
                    continue
                sig = f'addAll({kind}{extra})'
                call = f'a.addAll({source}{args})'
                for state in (empty, full):
                    yield owner, sig, state + call + '; ' + check
                    if owner == LONG or (obj and kind == scalar + '[]'):
                        yield owner, sig, state + 'return ' + call + ';'
            if kind != owner:
                yield owner, f'addAll({kind},int,int)', empty + (
                    f'try {{ a.addAll({source}, 3, 2); return -1; }} catch (Exception e) {{ return a.size; }}')
        yield it, f'<init>({owner})', first + f'var it = new {cursor}{generic}(a); a.iterator(); return it.next();'
        yield it, 'next()', first + 'return a.iterator().next();'
        yield it, 'next()', empty + 'try { a.iterator().next(); return false; } catch (Exception e) { return true; }'
        yield it, 'next()', first + (
            'var i = a.iterator(); a.iterator(); try { i.next(); return false; } catch (Exception e) { return true; }')
        yield it, 'remove()', full + (
            'var i = a.iterator(); var item = i.next(); i.remove(); return a.size == 2 && !a.contains(item);')
        yield it, 'remove()', first + (
            'var i = a.iterator(); try { i.remove(); return false; } catch (Exception e) { return true; }')
        yield it, 'reset()', full + 'var i = a.iterator(); i.next(); i.remove(); i.reset(); return i.toArray().size;'
        yield it, 'toArray()', full + 'var i = a.iterator(); i.next(); return i.toArray().size;'
        yield owner, 'iterator()', first + 'var i = a.iterator(); a.iterator(); return i == a.iterator();'
        yield owner, 'iterator()', first + (
            'Collections.allocateIterators = true; var i = a.iterator(); var j = a.iterator(); '
            'Collections.allocateIterators = false; return i != j && i.next() == j.next();')
        if obj:
            yield it, 'iterator()', first + 'var i = a.iterator(); return i.iterator() == i;'
            yield it, f'toArray({PACKAGE}Array)', first + (
                'var b = new Array<String>(); b.add("prior"); var c = a.iterator().toArray(b); '
                'return b == c && b.size == 2 && b.get(1) == "red";')
            yield owner, 'add(java.lang.Object)', 'var a = new ObjectSet<Object>(); ' + (
                'try { a.add(null); return false; } catch (Exception e) { return true; }')
            pair = ('var a = new ObjectSet<GridPoint2>(); var p = new GridPoint2(7, 2); '
                    'var q = new GridPoint2(7, 2); a.add(p); ')
            yield owner, 'get(java.lang.Object)', pair + 'return a.get(q) == p;'
            yield owner, 'add(java.lang.Object)', pair + 'return a.add(q);'
            yield owner, 'remove(java.lang.Object)', pair + 'return a.remove(q) && a.isEmpty();'
            yield owner, 'equals(java.lang.Object)', pair + 'var b = new ObjectSet<GridPoint2>(); b.add(q); return a.equals(b);'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object setCase{i}() {{ {body} }}\n'
        else:
            if 'new ObjectSet<' in body:
                body = re.sub(r'\.hasNext\b(?!\()', '.hasNextValue', body)
            body = re.sub(r'(?<=\d)[Lf]\b', '', body)
            body = re.sub(r'new (?:String|int|long)\[\]\{(.*?)\}', r'[\1]', body)
            body = body.replace('new Array<', 'new GdxArray<').replace('<String>', '<string>').replace('<Object>', '<unknown>')
            body = body.replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)')
            yield f'function setCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'setCase{i}()'
