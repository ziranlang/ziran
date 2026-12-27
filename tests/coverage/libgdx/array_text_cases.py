"""Observe array strings, large exact long values and Java narrowing boundaries."""

import re

PACKAGE = 'com.badlogic.gdx.utils.'
TYPES = {
    'IntArray': '0,2147483647,-2147483648',
    'LongArray': '4294967297L,-4294967299L,9007199254740991L',
    'ByteArray': '(byte)1,(byte)-128,(byte)127',
    'ShortArray': '(short)1,(short)-32768,(short)32767',
    'FloatArray': '0.1f,-0.0f,1e7f,1.4e-45f',
    'BooleanArray': 'true,false,true',
    'Array': '"one",null,"á😀"',
}


def fixtures():
    for name, values in TYPES.items():
        constructor = 'Array<Object>' if name == 'Array' else name
        base = f'var a = new {constructor}(9); '
        for suffix in ('', f'a.add({values}); ', f'a.add({values}); a.truncate(2); '):
            start = base + suffix
            yield name, 'toString()', start + 'return a.toString();'
            for separator in ('""', '" | "', 'null'):
                yield name, 'toString(java.lang.String)', start + f'return a.toString({separator});'
    base = 'var a = new LongArray(); a.add(4294967297L,-4294967299L,1L); '
    for signature, change in [('sort()', 'a.sort()'), ('incr(long)', 'a.incr(4294967299L)'),
                              ('incr(int,long)', 'a.incr(1,-2147483648L)'),
                              ('mul(long)', 'a.mul(-200L)'), ('mul(int,long)', 'a.mul(0,65535L)'),
                              ('set(int,long)', 'a.set(2,9007199254740991L)'),
                              ('replaceAll(long,long)', 'a.replaceAll(1L,4294967299L)')]:
        yield 'LongArray', signature, base + f'{change}; return a.toString();'
    yield 'LongArray', 'mul(long)', 'var a = new LongArray(); a.add(4294967297L,-4294967297L); a.mul(4294967295L); return a.toString();'
    yield 'LongArray', 'hashCode()', base + 'return a.hashCode();'
    yield 'LongArray', 'indexOf(long)', base + 'return a.indexOf(1L);'
    yield 'LongArray', 'contains(long)', base + 'return a.contains(4294967295L);'
    yield 'LongArray', 'equals(java.lang.Object)', base + 'var b = new LongArray(a); b.set(0,1L); return a.equals(b);'
    yield 'LongArray', 'get(int)', base + 'return a.get(1);'
    yield 'LongArray', 'removeIndex(int)', base + 'return a.removeIndex(0);'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object arrayTextCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'\((byte|short)\)', '', body).replace('var ', 'const ')
            body = re.sub(r'(?<=[0-9])[Lf]\b', '', body).replace('new Array<Object>', 'new GdxArray')
            yield f'function arrayTextCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield PACKAGE + owner, signature, f'arrayTextCase{i}()'
