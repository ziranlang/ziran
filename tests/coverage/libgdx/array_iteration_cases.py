"""Compare mutation visibility and backing storage during nested iteration."""
import re

PACKAGE = 'com.badlogic.gdx.utils.'
SNAPSHOT = PACKAGE + 'SnapshotArray'
DELAYED = PACKAGE + 'DelayedRemovalArray'
VALUES = 'new String[]{"bbb", "a", "cc", "a"}'
COMPARATOR = 'java.util.Comparator<String> c = (x, y) -> x.length() - y.length(); '
CHANGES = (
    ('set(int,java.lang.Object)', 'set(0, "new")'),
    ('insert(int,java.lang.Object)', 'insert(1, "new")'),
    ('insertRange(int,int)', 'insertRange(1, 2)'),
    ('swap(int,int)', 'swap(0, 2)'),
    ('replaceFirst(java.lang.Object,boolean,java.lang.Object)', 'replaceFirst("a", false, "new")'),
    ('replaceAll(java.lang.Object,boolean,java.lang.Object)', 'replaceAll("a", true, "new")'),
    ('pop()', 'pop()'), ('sort()', 'sort()'), ('sort(java.util.Comparator)', 'sort(c)'),
    ('reverse()', 'reverse()'), ('shuffle()', 'shuffle()'),
    ('truncate(int)', 'truncate(2)'), ('setSize(int)', 'setSize(6)'),
)
REMOVALS = (
    ('clear()', 'clear()'), ('removeIndex(int)', 'removeIndex(1)'),
    ('removeRange(int,int)', 'removeRange(0, 2)'),
    ('removeValue(java.lang.Object,boolean)', 'removeValue("a", false)'),
    ('removeValue(java.lang.Object,boolean)', 'removeValue("missing", true)'),
)
REMOVE_ALL = ('removeAll(com.badlogic.gdx.utils.Array,boolean)',
              'removeAll(new Array<String>(new String[]{"a", "cc"}), false)')


def fixtures():
    for owner in (SNAPSHOT, DELAYED):
        name = owner.split('.')[-1]
        new = f'var a = new {name}<Object>'
        yield owner, '<init>()', new + '(); return a.items.length;'
        yield owner, '<init>(int)', new + '(3); return a.items.length;'
        yield owner, '<init>(boolean,int)', new + '(false, 7); return a.ordered ? 0 : a.items.length;'
        yield owner, '<init>(java.lang.Object[])', (
            f'var values = {VALUES}; {new}(values); values[0] = "x"; return a.toString();')
        yield owner, '<init>(com.badlogic.gdx.utils.Array)', (
            f'var b = new Array<String>({VALUES}); {new}(b); b.clear(); return a.toString();')
        yield owner, '<init>(boolean,java.lang.Object[],int,int)', (
            f'{new}(false, {VALUES}, 1, 3); a.removeIndex(0); return a.toString();')
        yield owner, 'with(java.lang.Object[])', (
            f'var a = {name}.with({VALUES}); a.begin(); a.removeIndex(0); '
            'var before = a.toString(); a.end(); return before + "|" + a.toString();')
        for ordered in ('true', 'false'):
            base = f'var a = new {name}<String>({ordered}, {VALUES}, 0, 4); '
            for signature, call in (*CHANGES, *REMOVALS, REMOVE_ALL):
                prefix = base
                if call == 'sort(c)':
                    prefix += COMPARATOR
                if call == 'shuffle()':
                    prefix += 'MathUtils.random.setSeed(93); '
                edit = f'a.{call}; '
                if owner == SNAPSHOT:
                    yield owner, signature, prefix + 'var old = a.begin(); ' + edit + (
                        'var before = "" + old[0] + old[1] + old[2] + old[3] + (old == a.items); '
                        'a.end(); return before + "|" + a.toString();')
                elif (signature, call) in CHANGES:
                    yield owner, signature, prefix + 'a.begin(); a.begin(); a.end(); try { ' + edit + (
                        'return "accepted"; } catch (Exception e) { a.end(); ' + edit + 'return a.toString(); }')
                else:
                    # removeAll is inherited. Charge its delayed behavior to end().
                    member = 'end()' if (signature, call) == REMOVE_ALL else signature
                    yield owner, member, prefix + 'a.begin(); ' + edit + (
                        'var before = a.toString(); a.end(); return before + "|" + a.toString();')
        base = new + '(true, 8); a.add("x", "y", "z"); '
        if owner == SNAPSHOT:
            yield owner, 'begin()', base + 'var old = a.begin(); a.add("w"); return old == a.items && old[3] == "w";'
            yield owner, 'begin()', base + (
                'var outer = a.begin(); var inner = a.begin(); a.reverse(); a.end(); a.set(0, "new"); '
                'a.end(); return outer != inner && outer[0] == "x" && inner[0] == "x" && a.first() == "new";')
            yield owner, 'end()', base + (
                'var old = a.begin(); a.reverse(); a.end(); return old[0] == null && old[2] == null;')
            yield owner, 'end()', base + (
                'var old = a.begin(); a.reverse(); a.end(); a.begin(); a.set(0, "new"); '
                'a.end(); return old == a.items && old[0] == "new" && old[2] == "x";')
            yield owner, 'end()', base + 'a.end(); var old = a.begin(); a.end(); a.reverse(); return old == a.items;'
            continue
        yield owner, 'begin()', base + (
            'a.begin(); a.begin(); a.removeIndex(0); a.end(); var before = a.toString(); '
            'a.end(); return before + "|" + a.toString();')
        yield owner, 'end()', base + 'try { a.end(); return false; } catch (Exception e) { return true; }'
        yield owner, 'removeIndex(int)', base + 'a.begin(); a.removeIndex(1); return a.removeIndex(1);'
        yield owner, 'removeValue(java.lang.Object,boolean)', base + (
            'a.begin(); return a.removeValue("y", true) && a.removeValue("y", false) && !a.removeValue("u", true);')
        for ordered in ('true', 'false'):
            for operations in ('a.removeIndex(2); a.removeIndex(0); a.removeIndex(2);',
                               'a.removeRange(1, 2); a.removeRange(0, 1);',
                               'a.removeIndex(2); a.clear(); a.add("u", "v"); a.removeIndex(3);',
                               'a.clear(); a.add("u"); a.clear(); a.add("v", "w");',
                               'a.removeValue("y", false); a.add("u", "v", "w"); a.removeIndex(0);',
                               'a.removeAll(new Array<Object>(new String[]{"x", "z"}), false);'):
                yield owner, 'end()', base.replace('(true, 8)', f'({ordered}, 8)') + (
                    f'a.begin(); {operations} a.end(); return a.toString();')


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object iterationCase{i}() {{ {body} }}\n'
        else:
            body = body.replace(COMPARATOR, 'const c = (x: string, y: string) => x.length - y.length; ')
            body = re.sub(r'new String\[\]\{(.*?)\}', r'[\1]', body).replace('var ', 'const ')
            body = body.replace('new Array<', 'new GdxArray<').replace('<Object>', '<unknown>')
            body = body.replace('<String>', '<string>').replace('catch (Exception e)', 'catch (e)')
            yield f'function iterationCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'iterationCase{i}()'
