"""Compare logical order after wrapping, resizing, removal and iterator reuse."""

import re

LONG = 'com.badlogic.gdx.utils.LongQueue'
QUEUE = 'com.badlogic.gdx.utils.Queue'
ITERATOR = QUEUE + '$QueueIterator'
ITERABLE = QUEUE + '$QueueIterable'


def fixtures():
    empty = 'var a = new Queue<String>(); '
    small = 'var a = new Queue<String>(4); '
    full = small + 'a.addLast("a"); a.addLast("b"); a.addLast("c"); a.addLast("d"); '
    wrap = full + 'a.removeFirst(); a.removeFirst(); a.addLast("e"); a.addLast("f"); '
    mixed = empty + 'a.addFirst(null); a.addFirst("ab"); a.addLast("ab"); '
    yield QUEUE, '<init>()', empty + 'return a.size;'
    for size in (-1, 0, 1, 4, 16):
        yield QUEUE, '<init>(int)', ('try { var a = new Queue<String>(' + str(size) + '); '
            'a.addLast("v"); return a.first(); } catch (Exception e) { return "error"; }')
    for state in (empty, full, wrap, mixed, wrap + 'a.clear(); '):
        yield QUEUE, 'size', state + 'return a.size;'
        yield QUEUE, 'clear()', state + 'a.clear(); a.addFirst("r"); return a.toString();'
        for method in ('isEmpty', 'notEmpty', 'hashCode', 'toString'):
            yield QUEUE, method + '()', state + f'return a.{method}();'
        yield QUEUE, 'toString(java.lang.String)', state + 'return "<" + a.toString("|") + ">";'
        for method in ('addFirst', 'addLast'):
            yield QUEUE, method + '(java.lang.Object)', state + f'a.{method}("new"); return a.toString();'
        for method in ('removeFirst', 'removeLast', 'first', 'last'):
            yield QUEUE, method + '()', state + (
                f'try {{ return a.{method}() + ":" + a.toString(); }} catch (Exception e) {{ return "error"; }}')
        for additional in (-1, 0, 8):
            yield QUEUE, 'ensureCapacity(int)', state + (
                f'a.ensureCapacity({additional}); a.addLast("z"); return a.toString();')
    yield QUEUE, 'ensureCapacity(int)', 'var a = new Queue<String>(0); a.ensureCapacity(1); a.addFirst("x"); return a.first();'
    for state in (full, wrap, wrap + 'a.removeLast(); ', mixed):
        for index in (-1, 0, 1, 2, 3, 4):
            for method in ('get', 'removeIndex'):
                yield QUEUE, method + '(int)', state + (
                    f'try {{ var x = a.{method}({index}); a.addLast("g"); return x + ":" + a.toString(); }} '
                    'catch (Exception e) { return "error:" + a.toString(); }')
        for value in ('"c"', '"e"', '"ab"', 'null', '"missing"'):
            yield QUEUE, 'indexOf(java.lang.Object,boolean)', state + f'return a.indexOf({value},false);'
            yield QUEUE, 'removeValue(java.lang.Object,boolean)', state + (
                f'var removed = a.removeValue({value},false); return (removed ? "yes:" : "no:") + a.toString();')
    for capacity in (1, 3, 7):
        for index in (0, 1, 2):
            yield QUEUE, 'removeIndex(int)', (
                f'var a = new Queue<String>({capacity}); a.addLast("x"); a.addFirst("y"); a.addLast("z"); '
                'for (int i = 0; i < 24; i++) { a.addLast(a.removeFirst()); '
                f'a.addFirst(a.removeIndex({index})); a.addLast("a"); a.removeFirst(); }} '
                'return a.toString();')
    objects = 'var a = new Queue<GridPoint2>(); var p = new GridPoint2(2,3); a.addFirst(p); '
    for flag in ('true', 'false'):
        for value in ('p', 'new GridPoint2(2,3)', 'new GridPoint2(2,4)'):
            for method in ('indexOf', 'removeValue'):
                yield QUEUE, method + '(java.lang.Object,boolean)', objects + f'return a.{method}({value},{flag});'
    for method in ('equals', 'equalsIdentity'):
        for value in ('p', 'new GridPoint2(2,3)', 'new GridPoint2(2,4)'):
            yield QUEUE, method + '(java.lang.Object)', objects + (
                f'var b = new Queue<GridPoint2>(); b.addLast({value}); return a.{method}(b);')
        for other in ('null', '"other"', 'a', 'new Queue<String>()'):
            yield QUEUE, method + '(java.lang.Object)', wrap + f'return a.{method}({other});'
        yield QUEUE, method + '(java.lang.Object)', wrap + (
            'var b = new Queue<String>(); b.addLast("c"); b.addLast("d"); b.addLast("e"); b.addLast("f"); '
            f'return a.{method}(b);')
    for owner, name in ((ITERATOR, 'QueueIterator'), (ITERABLE, 'QueueIterable')):
        for flag in ('', ',true', ',false'):
            signature = f'<init>({QUEUE}' + (',boolean)' if flag else ')')
            yield owner, signature, wrap + (
                f'var it = new {name}<String>(a{flag}).iterator(); it.next(); '
                'try { it.remove(); return a.toString(); } catch (Exception e) { return "denied"; }')
    for owner, creation in ((QUEUE, 'a'), (ITERABLE, 'new QueueIterable<String>(a)')):
        base = wrap + f'var seq = {creation}; var it = seq.iterator(); '
        yield owner, 'iterator()', base + 'return "" + it.next() + it.next();'
        yield owner, 'iterator()', base + 'var b = seq.iterator(); try { it.hasNext(); return "bad"; } catch (Exception e) { return b.next(); }'
        yield owner, 'iterator()', base + 'it.next(); seq.iterator(); var b = seq.iterator(); return b == it ? b.next() : "bad";'
    it = wrap + 'var it = new QueueIterator<String>(a); '
    yield ITERATOR, 'iterator()', it + 'return it.iterator() == it;'
    yield ITERATOR, 'hasNext()', it + 'var s = ""; while (it.hasNext()) { s = s + it.next(); } return s;'
    yield ITERATOR, 'next()', it + 'return "" + it.next() + it.next();'
    yield ITERATOR, 'next()', empty + 'var it = new QueueIterator<String>(a); try { return it.next(); } catch (Exception e) { return "empty"; }'
    yield ITERATOR, 'reset()', it + 'it.next(); it.next(); it.reset(); return it.next();'
    yield ITERATOR, 'remove()', it + 'it.next(); it.next(); it.remove(); return it.next() + a.toString();'
    yield ITERATOR, 'remove()', it + 'try { it.remove(); return "bad"; } catch (Exception e) { return a.toString(); }'

    for signature, body in long_fixtures():
        yield LONG, signature, body


def long_fixtures():
    empty = 'var a = new LongQueue(); '
    full = ('var a = new LongQueue(4); a.addLast(-4294967297L); a.addLast(4294967297L); '
            'a.addLast(1L); a.addLast(0L); ')
    wrapped = full + 'a.removeFirst(); a.removeFirst(); a.addLast(4294967297L); a.addLast(1L); '
    grown = wrapped + 'a.addFirst(-9007199254740991L); a.addLast(9007199254740991L); '
    yield '<init>()', empty + 'return a.size;'
    for capacity in (-1, 0, 1, 7):
        yield '<init>(int)', (f'try {{ var a = new LongQueue({capacity}); a.addLast(1L); return a.first(); }} '
                              'catch (Exception e) { return "error"; }')
    for state, size in ((empty, 0), (full, 4), (wrapped, 4), (grown, 6), (grown + 'a.clear(); ', 0)):
        yield 'size', state + 'return a.size;'
        for method in ('isEmpty', 'notEmpty', 'toString', 'hashCode'):
            yield method + '()', state + f'return a.{method}();'
        for sep in ('""', '"|"', '" and "'):
            yield 'toString(java.lang.String)', state + f'return a.toString({sep});'
        for method in ('addFirst', 'addLast'):
            for value in (0, -1, 4294967297, -4294967297, 9007199254740991):
                yield method + '(long)', state + f'a.{method}({value}L); return a.toString();'
        for method in ('first', 'last', 'removeFirst', 'removeLast'):
            yield method + '()', state + 'try { return a.' + method + '(); } catch (Exception e) { return "error"; }'
            if size:
                yield method + '()', state + f'a.{method}(); return a.toString();'
        for method in ('get', 'removeIndex'):
            for i in range(-1, size + 1):
                yield method + '(int)', state + f'try {{ return a.{method}({i}); }} catch (Exception e) {{ return "error"; }}'
                if method == 'removeIndex' and 0 <= i < size:
                    yield 'removeIndex(int)', state + f'a.removeIndex({i}); a.addFirst(8L); a.addLast(-9L); return a.toString();'
        for value in (-1, 0, 1, 4294967297, -4294967297, 9007199254740991):
            yield 'indexOf(long)', state + f'return a.indexOf({value}L);'
            yield 'removeValue(long)', state + f'return a.removeValue({value}L);'
            yield 'removeValue(long)', state + f'a.removeValue({value}L); return a.toString();'
        for additional in (-1, 0, 1, 8):
            yield 'ensureCapacity(int)', state + f'a.ensureCapacity({additional}); a.addLast(9L); return a.toString();'
        yield 'clear()', state + 'a.clear(); a.addFirst(42L); return a.toString();'
        yield 'equals(java.lang.Object)', state + 'return a.equals(a);'
        yield 'equals(java.lang.Object)', state + 'return a.equals(null);'
        yield 'equals(java.lang.Object)', state + 'return a.equals(new Queue<String>());'
    for sequence in ((1, 0, 4294967297, 1), (1, 0, 1, 1), (1, 4294967297, 0, 1), (1,)):
        other = 'var b = new LongQueue(8); ' + ''.join(f'b.addLast({n}L); ' for n in sequence)
        yield 'equals(java.lang.Object)', wrapped + other + 'return a.equals(b);'
        yield 'hashCode()', wrapped + other + 'return a.hashCode() == b.hashCode();'
    yield 'ensureCapacity(int)', 'var a = new LongQueue(0); a.ensureCapacity(1); a.addFirst(-7L); return a.first();'


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'queueCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object queueCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)L\b', '', body)
            body = body.replace('<String>', '<string>').replace('var ', 'let ')
            body = body.replace('catch (Exception e)', 'catch (e)').replace('int i =', 'let i =')
            yield f'function queueCase{i}(): any {{ {body} }}\n'
