"""Array and Queue cursors and the shared allocation flag for map projections."""
import re

from collections_cases import MAPS, PACKAGE

ARRAY = PACKAGE + 'Array'
ITERATOR = ARRAY + '$ArrayIterator'
ITERABLE = ARRAY + '$ArrayIterable'
SETTINGS = PACKAGE + 'Collections'


def fixtures():
    yield SETTINGS, '<init>()', 'var a = new Collections(); return a != new Collections();'
    yield SETTINGS, 'allocateIterators', 'return Collections.allocateIterators;'
    empty = 'var a = new Array<String>(); '
    full = empty + 'a.add("x", "y", "z"); '
    for owner, name in ((ITERATOR, 'ArrayIterator'), (ITERABLE, 'ArrayIterable')):
        for flag in ('', ', true', ', false'):
            signature = f'<init>({ARRAY}' + (',boolean)' if flag else ')')
            yield owner, signature, full + (
                f'var it = new {name}<String>(a{flag}).iterator(); it.next(); '
                'try { it.remove(); return a.toString(); } catch (Exception e) { return "denied"; }')
    for ordered in ('true', 'false'):
        start = f'var a = new Array<String>({ordered}, 1); a.add("a", null, "b", "c"); '
        it = start + 'var it = a.iterator(); '
        yield ARRAY, 'iterator()', it + 'return it.next();'
        yield ITERATOR, 'iterator()', it + 'return it.iterator() == it;'
        yield ITERATOR, 'next()', it + 'it.next(); return it.next() == null;'
        yield ITERATOR, 'next()', it + 'it.next(); a.set(1, "changed"); return it.next();'
        yield ITERATOR, 'reset()', it + 'it.next(); it.next(); it.reset(); return it.next();'
        yield ITERATOR, 'hasNext()', it + 'a.clear(); return it.hasNext();'
        yield ITERATOR, 'hasNext()', it + 'it.next(); a.truncate(1); a.add("again"); return it.hasNext();'
        for count in range(1, 5):
            remove = it + 'it.next(); ' * count + 'it.remove(); '
            yield ITERATOR, 'remove()', remove + 'return a.toString();'
            yield ITERATOR, 'remove()', remove + 'return it.hasNext() ? it.next() : "end";'
        yield ITERATOR, 'remove()', it + 'while (it.hasNext()) { it.next(); it.remove(); } return a.size;'
        yield ITERATOR, 'remove()', it + 'try { it.remove(); return false; } catch (Exception e) { return true; }'
    yield ITERATOR, 'next()', empty + 'try { return a.iterator().next(); } catch (Exception e) { return "empty"; }'
    yield ITERATOR, 'hasNext()', empty + 'var it = a.iterator(); a.add("x"); return it.hasNext();'
    for owner, create in ((ARRAY, 'a'), (ITERABLE, 'new ArrayIterable<String>(a)')):
        base = full + f'var seq = {create}; var first = seq.iterator(); first.next(); '
        for action in ('first.hasNext()', 'first.next()', 'first.reset(); first.hasNext()'):
            yield owner, 'iterator()', base + ('var second = seq.iterator(); try { ' + action +
                '; return "bad"; } catch (Exception e) { return second.next(); }')
        yield owner, 'iterator()', base + 'seq.iterator(); var again = seq.iterator(); return again == first ? again.next() : "bad";'
        yield owner, 'iterator()', base + 'var other = new ArrayIterable<String>(a); other.iterator(); return first.next();'
    # Always restore the process-wide switch before observing any iterator.
    for typ, init in (('Array', full), ('Queue', 'var a = new Queue<String>(); a.addLast("x"); a.addLast("y"); ')):
        for source in ('a', f'new {typ}Iterable<String>(a)'):
            allocated = init + f'var seq = {source}; var cached = seq.iterator(); Collections.allocateIterators = true; '
            allocated += 'var first = seq.iterator(); var second = seq.iterator(); Collections.allocateIterators = false; '
            yield SETTINGS, 'allocateIterators', allocated + 'return first != second && first != cached && second != cached;'
            yield SETTINGS, 'allocateIterators', allocated + 'first.next(); return "" + cached.next() + first.next() + second.next();'
            yield SETTINGS, 'allocateIterators', allocated + 'seq.iterator(); return first.hasNext() && second.hasNext();'
    for name, generic, keytype, valtype in MAPS:
        typ = name + ('<' + generic + '>' if generic else '')
        key = '7' if keytype == 'int' else '4294967297L' if keytype == 'long' else '"key"'
        value = '"item"' if valtype == 'java.lang.Object' else '3'
        base = f'var map = new {typ}(); map.put({key}, {value}); '
        entry = PACKAGE + name + '$Entry'
        values = {'long': ('-4294967297L', '0L', '9007199254740991L'), 'int': ('-12', '0', '123456789'), 'float': ('-0.0f', '2.5f', '1.0e-7f'),
                  'java.lang.Object': ('"red"', 'null', '"🔑"')}
        for sample in values[valtype]:
            yield entry, 'toString()', (f'var map = new {typ}(); map.put({key}, {sample}); '
                                        'return map.entries().next().toString();')
        yield entry, 'toString()', base + f'var e = map.entries().next(); e.value = {values[valtype][0]}; return e.toString();'
        yield PACKAGE + name, 'entries()', base + (
            'var it = map.entries(); var entry = it.next(); map.entries(); '
            'var again = map.entries(); return it == again && entry == again.next();')
        for projection in ('keys', 'values', 'entries'):
            get = f'map.{projection}()'
            yield PACKAGE + name, projection + '()', base + (
                f'var a = {get}; a.next(); {get}; var b = {get}; if (a != b) return false; b.next(); return true;')
            yield SETTINGS, 'allocateIterators', base + (
                f'Collections.allocateIterators = true; var a = {get}; var b = {get}; '
                'Collections.allocateIterators = false; a.next(); b.next(); return a != b;')
    yield SETTINGS, 'allocateIterators', 'return Collections.allocateIterators;'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object iteratorCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'new (\w+)<[^>]+>\(', r'new \1(', body).replace('var ', 'const ')
            body = re.sub(r'(?<=\d)[fL]\b', '', body)
            body = body.replace('new Array(', 'new GdxArray(').replace('catch (Exception e)', 'catch (e)')
            yield f'function iteratorCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'iteratorCase{i}()'
