"""API 37 object sparse arrays with lazy deletion, nulls and reference lookup."""
import json
from pathlib import Path
import re
import sys

import value_classes as values

PACKAGE = 'android/util/'
OBJECT = 'Ljava/lang/Object;'


def fixture(name, platform):
    owner = PACKAGE + name
    wide = name == 'LongSparseArray'
    key = 'J' if wide else 'I'
    first, last = ('-4294967301L', '4294967303L') if wide else ('-2147483648', '2147483647')
    caller = 'Check' + name
    ids = []
    lines = [f'''import android.util.{name};
public class {caller} {{
    static int exercise({name}<String> a) {{
        int total = 0;
        for (int round = 0; round < 16; round++) {{
            a.clear();
            for (int i = 0; i < 64; i++) {{
                a.append((i * 37 + round) % 64 - 32, i % 3 == 0 ? "red" : "blue");
            }}
            for (int i = 0; i < 64; i += 3) a.removeAt(i);
            for (int i = -32; i < 32; i += 5) a.put(i, "green");
            for (int i = 0; i < a.size(); i++) {{
                total += (int)a.keyAt(i) + a.valueAt(i).length() + a.indexOfKey(i - 22);
            }}
        }}
        return total;
    }}
    static String exceptions() {{
        String result = "";
        try {{ new {name}<String>(-1); }}
        catch (NegativeArraySizeException e) {{ result += "capacity/"; }}
        {name}<String> a = new {name}<>(0);
        try {{ a.removeAt(0); }}
        catch (ArrayIndexOutOfBoundsException e) {{ result += "remove/"; }}
        a.put(7, "x");
        try {{ a.keyAt(-1); }}
        catch (ArrayIndexOutOfBoundsException e) {{ result += "key/"; }}
        try {{ a.valueAt(1); }}
        catch (ArrayIndexOutOfBoundsException e) {{ result += "value/"; }}
        try {{ a.setValueAt(1, "invalid"); }}
        catch (ArrayIndexOutOfBoundsException e) {{ result += "set/"; }}
        return result + a.get(7);
    }}
    public static void main(String[] args) {{''']

    def statement(line):
        lines.append('        ' + line + ';')

    def observe(method, expression):
        ids.append(owner + '#' + method)
        statement(f'System.out.println({expression})')

    statement(f'{name}<String> a = new {name}<>()')
    observe('<init>()V', 'a.toString() + "/" + exceptions()')
    statement(f'{name}<String> b = new {name}<String>(1)')
    observe('<init>(I)V', 'b.size() + "/" + exercise(b)')
    statement('a.put(7, "old")')
    statement('a.put(7, "seven")')
    statement('a.put(0, null)')
    observe(f'put({key}{OBJECT})V', 'a.toString()')
    observe(f'get({key}){OBJECT}', 'a.get(7) + "/" + a.get(8)')
    observe(f'get({key}{OBJECT}){OBJECT}', 'a.get(0, "absent") + "/" + a.get(8, "absent")')
    statement(f'a.append({last}, "last")')
    statement(f'a.append({first}, "first")')
    statement('a.append(-3, "repeat")')
    statement('a.append(3, "repeat")')
    observe(f'append({key}{OBJECT})V', 'a.toString()')
    observe(f'keyAt(I){key}', 'a.keyAt(0) + "/" + a.keyAt(5)')
    observe(f'valueAt(I){OBJECT}', 'a.valueAt(0) + "/" + a.valueAt(2) + "/" + a.valueAt(5)')
    observe(f'indexOfKey({key})I', 'a.indexOfKey(7) + "/" + a.indexOfKey(2) + "/" + a.indexOfKey(8)')
    # Equal-looking distinct references must not alias in indexOfValue.
    statement(f'{name}<StringBuilder> refs = new {name}<>()')
    statement('StringBuilder shared = new StringBuilder("x")')
    statement('refs.put(1, shared)')
    statement('refs.put(2, shared)')
    observe(f'indexOfValue({OBJECT})I', 'refs.indexOfValue(shared) + "/" + '
            'refs.indexOfValue(new StringBuilder("x")) + "/" + a.indexOfValue(null) + "/" + a.indexOfValue("repeat")')
    if not wide:
        observe('contains(I)Z', 'a.contains(0) + "/" + a.contains(100)')
        statement('a.set(7, "new")')
        observe(f'set(I{OBJECT})V', 'a.get(7)')
        observe('contentEquals(Landroid/util/SparseArray;)Z', 'a.contentEquals(a.clone()) + "/" + '
                'a.contentEquals(null) + "/" + a.contentEquals(b)')
        observe('contentHashCode()I', 'a.contentHashCode() + "/" + b.contentHashCode()')
    statement('a.delete(-3)')
    statement('a.delete(100)')
    observe(f'delete({key})V', 'a.get(-3, "deleted") + "/" + a.get(3)')
    statement(f'{name}<String> copy = a.clone()')
    statement('a.put(-3, "restored")')
    observe(f'clone()L{owner};', 'copy.get(-3, "deleted") + "/" + a.get(-3)')
    # Index 3 still names key 3 because get and clone do not compact.
    statement('copy.removeAt(3)')
    observe('removeAt(I)V', 'copy.get(3, "gone") + "/" + copy.get(7)')
    statement('copy.remove(7)')
    observe(f'remove({key})V', 'copy.get(7, "removed") + "/" + a.get(7)')
    observe('size()I', 'copy.size() + "/" + a.size()')
    statement('copy.setValueAt(1, "changed")')
    observe(f'setValueAt(I{OBJECT})V', 'copy.get(0) + "/" + a.get(0)')
    if not wide:
        statement('a.removeAtRange(1, 3)')
        observe('removeAtRange(II)V', 'a.toString()')
    statement(f'{name}<Object> self = new {name}<>()')
    statement('self.put(5, self)')
    observe('toString()Ljava/lang/String;', 'self.toString() + "/" + copy.toString()')
    statement('copy.clear()')
    statement('copy.append(-1, "reused")')
    observe('clear()V', 'copy.toString() + "/" + copy.size() + "/" + a.size()')
    if set(ids) != values.members(platform.read(owner + '.class'), owner):
        raise ValueError('Unexpected object sparse array SDK surface for ' + owner)
    return caller, dict(ids=ids, source='\n'.join([*lines, '    }', '}', '']))


def generate(archive, platform):
    def source(owner, *ranges):
        body = archive.read('src/' + owner + '.java').decode()
        if ranges:
            lines = body.splitlines(keepends=True)
            body = ''.join(''.join(lines[first-1:last]) for first, last in ranges)
        body = re.sub(r'^ *(?:import android\.(?:annotation|compat)|@android.ravenwood|'
                      r'@UnsupportedAppUsage).*$', '', body, flags=re.M)
        return body.replace('@NonNull ', '').replace('@Nullable ', '')

    sources = {PACKAGE + name: source(PACKAGE + name) for name in
               ('SparseArray', 'ContainerHelpers', 'EmptyArray', 'UtilConfig')}
    # Omit the hidden predicate API and parcel adapter and their imports.
    owner = PACKAGE + 'LongSparseArray'
    sources[owner] = source(owner, (17, 18), (22, 23), (27, 149), (162, 496)) + '}\n'
    for name, ranges in [('GrowingArrayUtils', [(45, 57), (63, 88), (131, 185), (211, 213)]),
                         ('ArrayUtils', [(66, 68), (74, 76), (82, 84), (87, 90)])]:
        owner = 'com/android/internal/util/' + name
        # Keep growth, insertion and copy semantics. Allocate on the JVM instead of ART.
        body = source(owner, *ranges).replace('VMRuntime.getRuntime().newUnpaddedArray(',
                                              'java.lang.reflect.Array.newInstance(')
        sources[owner] = f'package com.android.internal.util; public class {name} {{\n{body}}}\n'
    return sources, dict(fixture(name, platform) for name in ('SparseArray', 'LongSparseArray'))


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
