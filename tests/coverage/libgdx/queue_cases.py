"""Compare logical order after wrapping, resizing, removal and iterator reuse."""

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


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'queueCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object queueCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('<String>', '<string>').replace('var ', 'let ')
            body = body.replace('catch (Exception e)', 'catch (e)').replace('int i =', 'let i =')
            yield f'function queueCase{i}(): any {{ {body} }}\n'
