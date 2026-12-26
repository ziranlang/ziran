"""Compare observable libGDX bit storage, searches, mutation and set algebra."""

OWNER = 'com.badlogic.gdx.utils.Bits'


def fixtures():
    empty = 'Bits a = new Bits(); '
    base = empty + 'a.set(0); a.set(31); a.set(32); a.set(63); a.set(64); a.set(137); '
    yield '<init>()', empty + 'return a.numBits();'
    for size in (0, 1, 63, 64, 65, 127, 128, 4096):
        yield '<init>(int)', f'return new Bits({size}).numBits();'
    yield f'<init>({OWNER})', base + (
        'Bits b = new Bits(a); b.clear(137); a.clear(31); '
        'return b.numBits() + b.length() + a.length() + (b.get(31) ? 1 : 0);')
    for index in (-1, 0, 1, 30, 31, 32, 33, 62, 63, 64, 65, 127, 137, 138, 191, 192, 501):
        yield 'get(int)', base + f'return a.get({index}) ? 1 : 0;'
        for method in ('nextSetBit', 'nextClearBit'):
            yield method + '(int)', base + f'return a.{method}({index});'
    for index in (0, 31, 32, 63, 64, 127, 511):
        yield 'set(int)', empty + f'a.set({index}); a.set({index}); return a.length();'
        yield 'flip(int)', base + f'a.flip({index}); return a.get({index}) ? 1 : 0;'
        yield 'clear(int)', base + f'a.clear({index}); return a.nextSetBit({index}) + a.numBits();'
        for method in ('getAndSet', 'getAndClear'):
            yield method + '(int)', base + (
                f'boolean before = a.{method}({index}); boolean after = a.{method}({index}); '
                f'return (before ? 100 : 0) + (after ? 10 : 0) + (a.get({index}) ? 1 : 0);')
    yield 'clear()', base + 'a.clear(); return a.length() + a.numBits();'
    yield 'nextClearBit(int)', empty + 'for (int i=0; i<128; i++) a.set(i); return a.nextClearBit(31);'
    for state in (empty, base, base + 'a.clear(137); ', base + 'a.clear(); '):
        for method in ('numBits', 'length'):
            yield method + '()', state + f'return a.{method}();'
        for method in ('notEmpty', 'isEmpty'):
            yield method + '()', state + f'return a.{method}() ? 1 : 0;'
    for state in (empty, base, empty + 'a.set(31); ', empty + 'a.set(62); ',
                  empty + 'a.set(63); ', 'Bits a = new Bits(128); a.set(63); ',
                  base + 'a.set(255); ', base + 'a.set(355); a.set(507); ', base + 'a.set(511); a.clear(511); '):
        yield 'hashCode()', state + 'try { return a.hashCode(); } catch (Exception e) { return -99; }'
    for other in ('Bits b = new Bits(); ', 'Bits b = new Bits(a); ', 'Bits b = a; ',
                  'Bits b = new Bits(); b.set(31); ', 'Bits b = new Bits(512); b.set(63); b.set(256); ',
                  'Bits b = new Bits(a); b.set(300); b.clear(300); '):
        for method in ('and', 'andNot', 'or', 'xor'):
            operation = base + other + f'a.{method}(b); '
            yield f'{method}({OWNER})', operation + 'return a.numBits() * 1000 + a.length();'
            yield f'{method}({OWNER})', operation + (
                'return a.nextSetBit(0) + 3*a.nextSetBit(30) + 7*a.nextSetBit(63) + 11*a.nextSetBit(128);')
        for method in ('containsAll', 'intersects'):
            yield f'{method}({OWNER})', base + other + f'return a.{method}(b) ? 1 : 0;'
        yield 'equals(java.lang.Object)', base + other + 'return a.equals(b) ? 1 : 0;'
    yield f'<init>({OWNER})', 'try { new Bits(null); return 0; } catch (Exception e) { return 1; }'
    for method in ('and', 'andNot', 'or', 'xor', 'containsAll', 'intersects'):
        yield f'{method}({OWNER})', base + (
            f'try {{ a.{method}(null); return 0; }} catch (Exception e) {{ return 1; }}')
    for other in ('null', '"other"'):
        yield 'equals(java.lang.Object)', base + f'return a.equals({other}) ? 1 : 0;'


def cases():
    for i, (signature, _) in enumerate(fixtures()):
        yield OWNER, signature, f'bitsCase{i}()'


def helpers(language):
    for i, (_, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static int bitsCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('Bits a =', 'const a =').replace('Bits b =', 'const b =')
            body = body.replace('boolean ', 'const ').replace('int i=', 'let i=')
            body = body.replace('catch (Exception e)', 'catch (e)')
            yield f'function bitsCase{i}(): number {{ {body} }}\n'
