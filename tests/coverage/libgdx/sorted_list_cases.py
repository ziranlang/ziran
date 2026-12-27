"""Observe signed key ordering, replacement, pooled nodes and cursor reuse."""

PACKAGE = 'com.badlogic.gdx.utils.'
LIST = PACKAGE + 'SortedIntList'
NODE = LIST + '$Node'
CURSOR = LIST + '$Iterator'


def fixtures():
    empty = 'var a = new SortedIntList<String>(); '
    yield LIST, '<init>()', empty + 'return a != new SortedIntList<String>();'
    yield NODE, '<init>()', 'var n = new Node<String>(); return n.index == 0 && n.value == null;'
    yield NODE, 'value', 'var n = new Node<String>(); n.value = "hello"; return n.value;'
    yield NODE, 'index', 'var n = new Node<String>(); n.index = -81; return n.index;'
    for method in ('isEmpty', 'notEmpty', 'size'):
        yield LIST, method + '()', empty + f'return a.{method}();'
    yield LIST, 'get(int)', empty + 'return a.get(0) == null;'
    yield CURSOR, 'hasNext()', empty + 'return a.iterator().hasNext();'
    yield CURSOR, 'next()', empty + 'try { a.iterator().next(); return false; } catch (Exception e) { return true; }'
    for sequence in ((0, -10, 3, -5, 7), (7, 3, 0, -5, -10), (-10, -5, 0, 3, 7),
                     (0, -2147483648, 2147483647, 7, -10)):
        start = empty
        for i, key in enumerate(sequence):
            insert = f'a.insert({key}, "v{i}")'
            yield LIST, 'insert(int,java.lang.Object)', start + f'return {insert} == null;'
            start += insert + '; '
        for method in ('isEmpty', 'notEmpty', 'size'):
            yield LIST, method + '()', start + f'return a.{method}();'
        for key in (*sequence, 2, -11, 8):
            yield LIST, 'get(int)', start + f'return a.get({key});'
        for key in sequence:
            overwrite = start + f'var old = a.insert({key}, "new"); '
            yield LIST, 'insert(int,java.lang.Object)', overwrite + f'return "" + old + a.size() + a.get({key});'
        for i in range(len(sequence)):
            cursor = start + 'var it = a.iterator(); ' + 'it.next(); ' * i
            yield CURSOR, 'hasNext()', cursor + 'return it.hasNext();'
            yield CURSOR, 'next()', cursor + 'return it.next().index;'
            yield NODE, 'value', cursor + 'return it.next().value;'
            yield NODE, 'index', cursor + 'var n = it.next(); int k = n.index; n.index = k + 1; return a.get(k) == null;'
            removed = cursor + 'var n = it.next(); it.remove(); '
            yield CURSOR, 'remove()', removed + 'return a.get(n.index) == null && a.size() == 4;'
            yield CURSOR, 'remove()', removed + 'return it.hasNext() ? it.next().value : "last";'
        yield CURSOR, 'remove()', start + 'var it = a.iterator(); it.remove(); return a.size();'
        yield CURSOR, 'remove()', start + 'var it = a.iterator(); while (it.hasNext()) { it.next(); it.remove(); } return a.isEmpty();'
        yield LIST, 'clear()', start + 'a.clear(); a.clear(); return a.size();'
        yield LIST, 'clear()', start + 'var n = a.iterator().next(); a.clear(); a.insert(1,"one"); return n == a.iterator().next();'
        yield LIST, 'clear()', start + 'var it = a.iterator(); ' + 'it.next(); ' * 4 + (
            'var n = it.next(); a.clear(); a.insert(1,"one"); return n == a.iterator().next();')
        yield NODE, 'value', start + 'var n = a.iterator().next(); n.value = "new"; return a.get(n.index);'
        yield LIST, 'iterator()', start + 'var it = a.iterator(); it.next(); var other = a.iterator(); return it == other && it.next() == a.iterator().next();'
        yield LIST, 'iterator()', start + ('Collections.allocateIterators = true; var it = a.iterator(); var other = a.iterator(); '
                                         'Collections.allocateIterators = false; return it != other && it.next() == other.next();')


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            body = body.replace('new Node<String>()', 'SortedNodes.create()')
            yield f'static Object sortedListCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('var ', 'const ').replace('int k', 'const k').replace('<String>', '')
            body = body.replace('new Node()', 'new SortedListNode()')
            body = body.replace('catch (Exception e)', 'catch (e)')
            yield f'function sortedListCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'sortedListCase{i}()'


def java_import(directory):
    # The model hierarchy also imports a class named Node.
    path = directory / 'probes/SortedNodes.java'
    path.parent.mkdir(exist_ok=True)
    path.write_text('''package probes;
import com.badlogic.gdx.utils.SortedIntList.Node;
public final class SortedNodes {
    public static Node<String> create() { return new Node<String>(); }
}
''')
    return 'import probes.SortedNodes;\n'
