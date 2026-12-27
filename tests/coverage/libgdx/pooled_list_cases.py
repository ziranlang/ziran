"""Observe both traversal directions, removal, null payloads and bounded item reuse."""

OWNER = 'com.badlogic.gdx.utils.PooledLinkedList'


def fixtures():
    for limit in (-1, 0, 1, 3):
        create = f'var a = new PooledLinkedList<String>({limit}); '
        base = create + 'a.add("middle"); a.addFirst("left"); a.add("right"); '
        yield '<init>(int)', create + 'return a.size();'
        yield 'size()', base + 'a.removeLast(); a.addFirst("new"); return a.size();'
        yield 'add(java.lang.Object)', create + 'a.add("first"); a.iter(); a.add("last"); return ""+a.next()+a.next();'
        yield 'addFirst(java.lang.Object)', create + 'a.addFirst("first"); a.addFirst("last"); a.iterReverse(); return ""+a.previous()+a.previous();'
        yield 'removeLast()', create + 'return a.removeLast() == null;'
        yield 'removeLast()', base + 'return ""+a.removeLast()+a.removeLast()+a.removeLast()+":"+a.size();'
        # A cursor still points at the removed item. Reusing it exposes the pool bound.
        for removals in (1, 2, 3):
            yield 'removeLast()', base + 'a.iterReverse(); ' + 'a.removeLast(); ' * removals + 'a.add("new"); return a.previous();'
        for start, step, other in [('iter', 'next', 'previous'), ('iterReverse', 'previous', 'next')]:
            begin = f'a.{start}(); '
            visit = f'a.{step}(); '
            observe = f'return ""+a.size()+":"+a.{step}()+":"+a.{step}()+":"+a.{step}();'
            yield start + '()', base + begin + visit + begin + observe
            yield step + '()', create + begin + f'return a.{step}() == null;'
            yield step + '()', base + begin + visit * 3 + f'return a.{step}() == null;'
            yield step + '()', base + begin + visit + f'a.{other}(); return a.{step}();'
            for count in range(4):
                state = base + begin + visit * count + 'a.remove(); a.remove(); '
                yield 'remove()', state + observe
                yield 'remove()', state + begin + observe
            yield 'clear()', base + begin + visit + 'a.clear(); a.addFirst("new"); ' + begin + observe
            with_null = create + 'a.add("first"); a.add(null); a.add("last"); '
            yield 'clear()', with_null + 'a.clear(); ' + begin + observe
            yield 'clear()', with_null + 'a.clear(); a.remove(); ' + begin + observe


def helpers(language):
    for index, (_, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object pooledListCase{index}() {{ {body} }}\n'
        else:
            body = body.replace('var ', 'const ').replace('<String>', '<string>')
            yield f'function pooledListCase{index}(): any {{ {body} }}\n'


def cases():
    for index, (signature, _) in enumerate(fixtures()):
        yield OWNER, signature, f'pooledListCase{index}()'
