"""Compare all public primitive sparse array members with API 37 Android sources."""
import json
from pathlib import Path
import re
import sys

import value_classes as values

PACKAGE = 'android/util/'
# Long values straddle the signed int limits but remain exact on all executors.
CASES = {
    'Int': ('I', '-2147483648', '2147483647', '73'),
    'Long': ('J', '-4294967301L', '4294967303L', '73L'),
    'Boolean': ('Z', 'false', 'true', 'true'),
}


def fixture(kind, platform):
    desc, low, high, other = CASES[kind]
    name = 'Sparse' + kind + 'Array'
    owner = PACKAGE + name
    caller = 'CheckSparse' + kind
    # Only the straight-line main contributes IDs. Repeat a mixed workload in
    # the same process and observe a checksum including key and value order.
    lines = [f'''import android.util.{name};
public class {caller} {{
    static int exercise({name} a) {{
        int sum = 0;
        for (int round = 0; round < 16; round++) {{
            a.clear();
            for (int i = 0; i < 64; i++) {{
                a.append((i * 37 + round) % 64 - 32, i % 3 == 0 ? {low} : {high});
            }}
            for (int i = -32; i < 32; i += 3) a.delete(i);
            for (int i = 0; i < a.size(); i++) {{
                sum += a.keyAt(i) + a.indexOfKey(i - 22);
                if (a.valueAt(i) == {high}) sum += i;
            }}
        }}
        return sum;
    }}
    public static void main(String[] args) {{''']
    ids = []

    def observe(method, expression):
        ids.append(owner + '#' + method)
        lines.append('        System.out.println(' + expression + ');')

    lines.append(f'        {name} a = new {name}();')
    observe('<init>()V', 'a.toString()')
    lines.append(f'        {name} b = new {name}(1);')
    observe('<init>(I)V', 'b.size() + "/" + exercise(b)')
    observe('get(I)' + desc, 'a.get(42)')
    observe(f'get(I{desc}){desc}', f'a.get(42, {high})')
    lines.extend([f'        a.put(10, {low});', f'        a.put(-4, {high});',
                  f'        a.put(10, {other});'])
    observe(f'put(I{desc})V', 'a.get(10) + "/" + a.get(-4) + "/" + a.size()')
    lines.extend([f'        a.append(2147483647, {high});', f'        a.append(0, {low});',
                  f'        a.append(-2147483648, {low});', f'        a.append(10, {high});'])
    observe(f'append(I{desc})V', 'a.toString()')
    observe('size()I', 'a.size()')
    observe('keyAt(I)I', 'a.keyAt(0) + "/" + a.keyAt(4)')
    observe('valueAt(I)' + desc, 'a.valueAt(0) + "/" + a.valueAt(3)')
    observe('indexOfKey(I)I', 'a.indexOfKey(-4) + "/" + a.indexOfKey(1) + "/" + a.indexOfKey(11)')
    observe(f'indexOfValue({desc})I', f'a.indexOfValue({high}) + "/" + a.indexOfValue({low})')
    lines.append(f'        {name} copy = a.clone();')
    observe(f'clone()L{owner};', 'copy.toString()')
    if kind != 'Long':
        lines.append(f'        copy.setValueAt(1, {low});')
        observe(f'setValueAt(I{desc})V', 'copy.valueAt(1) + "/" + a.valueAt(1)')
    if kind == 'Boolean':
        observe('equals(Ljava/lang/Object;)Z', 'a.equals(copy) + "/" + a.equals(a.clone()) + "/" + '
                'a.equals(null) + "/" + a.equals("x")')
        observe('hashCode()I', 'a.hashCode() + "/" + copy.hashCode() + "/" + b.hashCode()')
    lines.extend(['        copy.delete(33);', '        copy.delete(-4);'])
    observe('delete(I)V', f'copy.get(-4, {low}) + "/" + copy.indexOfKey(-4) + "/" + a.size()')
    lines.append('        copy.removeAt(1);')
    observe('removeAt(I)V', 'copy.keyAt(1) + "/" + copy.size()')
    observe('toString()Ljava/lang/String;', 'copy.toString() + "/" + a.toString()')
    lines.append('        copy.clear();')
    observe('clear()V', f'copy.toString() + "/" + copy.indexOfValue({low}) + "/" + a.size()')
    if set(ids) != values.members(platform.read(owner + '.class'), owner):
        raise ValueError('Unexpected sparse array SDK surface for ' + owner)
    return caller, dict(ids=ids, source='\n'.join([*lines, '    }', '}', '']))


def generate(archive, platform):
    sources = {}
    for name in ('SparseIntArray', 'SparseLongArray', 'SparseBooleanArray',
                 'ContainerHelpers', 'EmptyArray', 'UtilConfig'):
        owner = PACKAGE + name
        source = archive.read('src/' + owner + '.java').decode()
        source = re.sub(r'^ *(?:import android\.(?:annotation|compat)|@android.ravenwood|'
                        r'@UnsupportedAppUsage).*$', '', source, flags=re.M)
        sources[owner] = source.replace('@NonNull ', '').replace('@Nullable ', '')
    # Keep Android's primitive insert, append and growth policy. Only the ART
    # allocation intrinsic is replaced with the host JVM's array allocator.
    for name, ranges in [('GrowingArrayUtils', [(63, 103), (152, 213)]), ('ArrayUtils', [(66, 76)])]:
        owner = 'com/android/internal/util/' + name
        lines = archive.read('src/' + owner + '.java').decode().splitlines(keepends=True)
        body = ''.join(''.join(lines[first-1:last]) for first, last in ranges)
        body = body.replace('VMRuntime.getRuntime().newUnpaddedArray(', 'java.lang.reflect.Array.newInstance(')
        sources[owner] = f'package com.android.internal.util; public class {name} {{\n{body}}}\n'
    return sources, dict(fixture(kind, platform) for kind in CASES)


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
