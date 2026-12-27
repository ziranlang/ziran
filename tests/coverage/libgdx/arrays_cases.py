"""Stateful upstream/ZX primitive-array programs, with no adapter dispatch."""

TYPES = [('IntArray', 'int'), ('FloatArray', 'float'), ('ByteArray', 'byte'), ('ShortArray', 'short'), ('CharArray', 'char'), ('LongArray', 'long')]


def scenarios(name, primitive):
    p = lambda value: f'{value}L' if primitive == 'long' else f'({primitive}){value}'
    base = f'{name} a = new {name}(true, 2); a.add({p(3)}, {p(7)}); '
    # Every result observes the real backing storage, size or method result.
    # Ordered and unordered cases are distinct inputs of the same API row.
    rows = [
        (f'<init>({primitive}[])', f'{primitive}[] source = new {primitive}[] {{ {p(3)}, {p(7)}, {p(9)} }}; {name} a = new {name}(source); source[0] = {p(8)}; return a.get(0)*10 + a.size;'),
        (f'<init>(boolean,{primitive}[],int,int)', f'{primitive}[] source = new {primitive}[] {{ {p(3)}, {p(7)}, {p(9)} }}; {name} a = new {name}(false,source,1,2); return a.get(0)*100 + a.get(1)*10 + (a.ordered ? 1 : 0);'),
        ('<init>()', f'{name} a = new {name}(); return a.items.length;'),
        ('<init>(int)', f'{name} a = new {name}(3); return a.items.length;'),
        ('<init>(boolean,int)', f'{name} a = new {name}(false,3); return a.ordered ? 1 : a.items.length;'),
        (f'<init>({name})', base + f'{name} b = new {name}(a); a.set(0,{p(9)}); return b.get(0);'),
        ('items', base + 'return a.items[1];'),
        ('size', base + 'return a.size;'),
        ('ordered', f'{name} a = new {name}(false,2); return a.ordered ? 1 : 0;'),
        (f'add({primitive})', base + f'a.add({p(4)}); return a.items[2] + a.size;'),
        (f'add({primitive},{primitive})', base + 'return a.get(1);'),
        (f'add({primitive},{primitive},{primitive})', base + f'a.add({p(1)},{p(2)},{p(4)}); return a.items[4] + a.size;'),
        (f'add({primitive},{primitive},{primitive},{primitive})', base + f'a.add({p(1)},{p(2)},{p(4)},{p(8)}); return a.items[5] + a.size;'),
        ('get(int)', base + 'return a.get(1);'),
        (f'set(int,{primitive})', base + f'a.set(1,{p(-2)}); return a.items[1];'),
        (f'incr(int,{primitive})', base + f'a.incr(1,{p(2)}); return a.get(1);'),
        (f'incr({primitive})', base + f'a.incr({p(2)}); return a.get(0) + a.get(1);'),
        (f'mul(int,{primitive})', base + f'a.mul(1,{p(-2)}); return a.get(1);'),
        (f'mul({primitive})', base + f'a.mul({p(-2)}); return a.get(0) + a.get(1);'),
        (f'insert(int,{primitive})', base + f'a.insert(0,{p(5)}); return a.get(0)*100 + a.get(1)*10 + a.get(2);'),
        ('swap(int,int)', base + 'a.swap(0,1); return a.get(0)*10 + a.get(1);'),
        (f'contains({primitive})', base + f'return a.contains({p(7)}) ? 1 : 0;'),
        (f'contains({primitive})', base + f'return a.contains({p(8)}) ? 1 : 0;'),
        (f'indexOf({primitive})', base + f'return a.indexOf({p(7)});'),
        (f'indexOf({primitive})', base + f'return a.indexOf({p(8)});'),
        (f'lastIndexOf({primitive})', base + f'a.add({p(3)}); return a.lastIndexOf({p(3)});'),
        (f'removeValue({primitive})', base + f'boolean changed = a.removeValue({p(3)}); return (changed ? 10 : 0) + a.get(0) + a.size;'),
        (f'removeValue({primitive})', base + f'return a.removeValue({p(8)}) ? -1 : a.size;'),
        ('removeIndex(int)', base + 'return a.removeIndex(0)*100 + a.get(0)*10 + a.size;'),
        ('pop()', base + 'return a.pop()*10 + a.size;'),
        ('peek()', base + 'return a.peek()*10 + a.size;'),
        ('first()', base + 'return a.first()*10 + a.size;'),
        ('notEmpty()', base + 'return a.notEmpty() ? a.size : -1;'),
        ('isEmpty()', base + 'a.clear(); return a.isEmpty() ? a.size : -1;'),
        ('clear()', base + 'a.clear(); return a.size*10 + a.items[0];'),
        ('shrink()', base + 'a.ensureCapacity(20); return a.shrink().length;'),
        ('ensureCapacity(int)', base + 'return a.ensureCapacity(20).length;'),
        ('setSize(int)', base + 'return a.setSize(9).length + a.size*100 + a.items[8];'),
        ('reverse()', base + 'a.reverse(); return a.get(0)*10 + a.get(1);'),
        ('truncate(int)', base + 'a.truncate(1); a.truncate(8); return a.size*10 + a.items[1];'),
        ('toArray()', base + f'{primitive}[] result = a.toArray(); a.set(0,{p(8)}); return result[0]*10 + result.length;'),
        (f'addAll({name})', base + 'a.addAll(a); return a.size*10 + a.get(3);'),
        (f'addAll({name},int,int)', base + 'a.addAll(a,1,1); return a.size*10 + a.get(2);'),
        (f'addAll({primitive}[])', base + f'{primitive}[] source = new {primitive}[] {{ {p(8)}, {p(9)} }}; a.addAll(source); return a.size*100 + a.get(2)*10 + a.get(3);'),
        (f'addAll({primitive}[],int,int)', base + f'{primitive}[] source = new {primitive}[] {{ {p(8)}, {p(9)} }}; a.addAll(source,1,1); return a.size*10 + a.get(2);'),
        ('removeRange(int,int)', base + f'a.add({p(5)},{p(9)}); a.removeRange(1,2); return a.size*100 + a.get(0)*10 + a.get(1);'),
        ('insertRange(int,int)', base + 'a.insertRange(1,1); return a.size*100 + a.get(1)*10 + a.get(2);'),
        (f'replaceFirst({primitive},{primitive})', base + f'a.add({p(3)}); boolean changed = a.replaceFirst({p(3)},{p(5)}); return (changed ? 100 : 0) + a.get(0)*10 + a.get(2);'),
        (f'replaceAll({primitive},{primitive})', base + f'a.add({p(3)}); return a.replaceAll({p(3)},{p(5)})*100 + a.get(0)*10 + a.get(2);'),
    ]
    unordered = base.replace('(true, 2)', '(false, 2)') + f'a.add({p(5)},{p(9)}); '
    rows += [
        ('size', base + f'a.size = 1; a.add({p(8)}); return a.items[1]*10 + a.size;'),
        ('items', base + f'a.items[0] = {p(9)}; return a.get(0);'),
        ('ordered', unordered + 'a.ordered = true; a.removeIndex(0); return a.get(0)*10 + a.size;'),
        (f'insert(int,{primitive})', unordered + f'a.insert(1,{p(4)}); return a.get(1)*100 + a.get(2)*10 + a.get(4);'),
        ('removeIndex(int)', unordered + 'a.removeIndex(0); return a.get(0)*10 + a.size;'),
        ('removeRange(int,int)', unordered + 'a.removeRange(0,1); return a.get(0)*100 + a.get(1)*10 + a.size;'),
        ('get(int)', base + 'try { a.get(2); return -1; } catch (Exception e) { return a.size; }'),
        ('ensureCapacity(int)', base + 'try { a.ensureCapacity(-1); return -1; } catch (Exception e) { return a.size; }'),
        ('setSize(int)', base + 'try { a.setSize(-1); return -1; } catch (Exception e) { return a.size; }'),
        ('clear()', base + 'a.clear(); return a.items.length;'),
        ('setSize(int)', base + 'a.clear(); a.setSize(2); return a.items[1];'),
        ('toArray()', base + f'{primitive}[] result = a.toArray(); result[0] = {p(9)}; return a.get(0);'),
        ('ensureCapacity(int)', base + f'{primitive}[] old = a.items; a.ensureCapacity(0); return old == a.items ? 1 : 0;'),
    ]
    rows += [
        ('shrink()', base + f'{primitive}[] old = a.items; return old == a.shrink() ? 1 : 0;'),
        ('pop()', f'{name} a = new {name}(); try {{ a.pop(); return 99; }} catch (Exception e) {{ return a.size; }}'),
        ('peek()', f'{name} a = new {name}(); try {{ a.peek(); return 99; }} catch (Exception e) {{ return a.size; }}'),
        ('first()', f'{name} a = new {name}(); try {{ a.first(); return 99; }} catch (Exception e) {{ return a.size; }}'),
        ('sort()', base + f'a.add({p(-4)},{p(2)}); a.sort(); return a.get(0)*100 + a.get(1)*10 + a.get(3);'),
        ('sort()', base + f'a.add({p(-4)}); a.truncate(2); a.sort(); return a.items[2];'),
        (f'with({primitive}[])', f'{name} a = {name}.with(new {primitive}[] {{ {p(7)}, {p(2)} }}); return a.size*10+a.get(0);'),
        (f'removeAll({name})', base + f'a.add({p(3)}); {name} b = new {name}(); b.add({p(3)},{p(3)}); boolean changed=a.removeAll(b); return (changed ? 100 : 0)+a.size*10+a.get(0);'),
        (f'removeAll({name})', base + f'{name} b = new {name}(); b.add({p(8)}); return a.removeAll(b) ? -1 : a.size;'),
        ('equals(java.lang.Object)', base + f'return a.equals(new {name}(a)) ? 1 : 0;'),
        ('equals(java.lang.Object)', base + 'return a.equals(a) ? 1 : 0;'),
        ('equals(java.lang.Object)', base + 'return a.equals(null) ? 1 : 0;'),
        ('equals(java.lang.Object)', unordered + f'return a.equals(new {name}(a)) ? 1 : 0;'),
        ('equals(java.lang.Object)', base + f'{name} b = new {name}(a); b.set(0,{p(8)}); return a.equals(b) ? 1 : 0;'),
        ('hashCode()', base + 'return a.hashCode();'),
        ('hashCode()', unordered + 'return a.hashCode()==a.hashCode() ? 1 : 0;'),
    ]
    if primitive=='float':
        rows += [('equals(java.lang.Object,float)', base + f'{name} b=new {name}(a); b.incr(0,0.01f); return a.equals(b,0.1f) ? 1 : 0;'),
                 ('equals(java.lang.Object,float)', base + f'{name} b=new {name}(a); b.incr(0,0.2f); return a.equals(b,0.1f) ? 1 : 0;')]
    if primitive in ['byte', 'short', 'int']:
        maximum = {'byte':127, 'short':32767, 'int':2147483647}[primitive]
        rows.append((f'incr(int,{primitive})', base + f'a.set(0,{p(maximum)}); a.incr(0,{p(1)}); return a.get(0);'))
        rows.append((f'mul(int,{primitive})', base + f'a.set(0,{p(maximum)}); a.mul(0,{p(maximum)}); return a.get(0);'))
    if primitive=='char':
        rows=[(sig.replace('equals(java.lang.Object)', 'equals(CharArray)'),body) for sig,body in rows]
        rows.append(('incr(int,char)',base+'a.set(0,(char)65535); a.incr(0,(char)2); return a.get(0);'))
    return rows


def fixtures():
    for name, primitive in TYPES:
        for signature, body in scenarios(name, primitive):
            yield name, signature, body
    # No short cast here. The int overload narrows the value after growing storage.
    for value in (-2147483648, -65537, -32769, -32768, -1, 0, 32767, 32768, 65535, 65536, 2147483647):
        start = f'ShortArray a = new ShortArray(1); a.add((short)7); a.add({value}); '
        yield 'ShortArray', 'add(int)', start + 'return a.get(1);'
        yield 'ShortArray', 'add(int)', start + 'return a.items[0] * 100 + a.items.length * 10 + a.size;'
    for name, _ in TYPES:
        yield name, 'ensureCapacity(int)', (f'{name} a = new {name}(); try {{ a.ensureCapacity(-13); return 0; }} '
                                            'catch (Exception e) { return e.getMessage().equals("additionalCapacity must be >= 0: -13") ? 1 : -1; }')


def cases():
    for index, (name, signature, _) in enumerate(fixtures()):
        yield 'com.badlogic.gdx.utils.' + name, signature, f'arrayCase{index}()'


def helpers(language):
    import re
    out = []
    for index, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            out.append(f'static double arrayCase{index}() {{ {body} }}')
        else:
            body = re.sub(r'\((?:int|float|byte|short|char|long)\)', '', body)
            body = re.sub(r'(?<=\d)[Lf]\b', '', body)
            body = re.sub(r'new (?:int|float|byte|short|char|long)\[\] \{([^}]*)\}', r'[\1]', body)
            body = re.sub(r'(?:IntArray|LongArray|FloatArray|ByteArray|ShortArray|CharArray|boolean|(?:int|float|byte|short|char|long)\[\]) (\w+)\s*=', r'const \1 =', body)
            body = body.replace('catch (Exception e)', 'catch (e)')
            body = re.sub(r'e.getMessage\(\).equals\(("[^"]+")\)', r'(e as Error).message === \1', body)
            out.append(f'function arrayCase{index}() {{ {body} }}')
    return '\n'.join(out) + '\n'
