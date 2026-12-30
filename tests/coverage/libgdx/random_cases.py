"""Seeded streams and unit directions compared to the upstream generator."""

import re

M = 'com.badlogic.gdx.math.MathUtils'
R = 'com.badlogic.gdx.math.RandomXS128'
V = 'com.badlogic.gdx.math.Vector'


def fixtures():
    yield R, '<init>()', ('var rng = new RandomXS128(); var first = rng.nextDouble(); '
                          'return first >= 0 && first < 1 && rng.nextInt(1) == 0;')
    for method in ('nextInt', 'nextLong'):
        for bound in (0, -1):
            yield R, method + ('(int)' if method == 'nextInt' else '(long)'), (
                f'var rng = new RandomXS128(42); try {{ rng.{method}({bound}); return 0; }} '
                'catch (IllegalArgumentException e) { return rng.nextInt(); }')
    for first, second in ((7, -2), (-1, 19), (0, 0), (1234567, 456)):
        pair = f'var rng = new RandomXS128({first},{second}); '
        for index in (0, 1, -1):
            yield R, 'getState(int)', pair + f'return rng.getState({index});'
        yield R, 'nextLong()', pair + 'return rng.nextLong();'
        yield R, 'getState(int)', pair + 'rng.nextLong(); return rng.getState(1);'
    for seed in (0, 1, -17, 42, 2147483647):
        init = f'var rng = new RandomXS128({seed}); '
        yield R, '<init>(long)', init + 'return rng.nextInt();'
        for second in (-2,0):
            yield R, '<init>(long,long)', f'return new RandomXS128({seed},{second}).nextInt();'
        yield R, 'setState(long,long)', init + 'rng.setState(7,-2); return rng.nextInt();'
        yield R, 'setSeed(long)', init + f'rng.nextInt(); rng.setSeed({seed}); return rng.nextInt();'
        for method in ('nextFloat()', 'nextDouble()', 'nextBoolean()', 'nextInt()'):
            yield R, method, init + f'rng.nextInt(); return rng.{method};'
        for n in (1, 7, 1000, 2147483647):
            yield R, 'nextInt(int)', init + f'return rng.nextInt({n});'
        for n in (7, 4294967301, 9007199254740991):
            yield R, 'nextLong(long)', init + f'return rng.nextLong({n}L);'
        for i in range(11):
            yield R, 'nextBytes(byte[])', init + f'var b = new byte[11]; rng.nextBytes(b); return b[{i}];'
        reset = f'MathUtils.random.setSeed({seed}); '
        yield M, 'random', reset + 'return MathUtils.random.nextInt();'
        yield M, 'random()', reset + 'return MathUtils.random();'
        for types, args in [('int', '17'), ('int,int', '-4,13'), ('int,int', '8,8'),
                            ('float', '2.75f'), ('float,float', '-3.25f,7.5f'),
                            ('long', '4294967311L'), ('long,long', '-34359738377L,999L'),
                            ('long,long', '9007199254740991L,-4000000000L')]:
            yield M, f'random({types})', reset + f'return MathUtils.random({args});'
        for dim in (2, 3, 4):
            initial = reset + f'var v = new Vector{dim}(); var result = v.setToRandomDirection(); '
            for expr in ('result == v', *('v.' + c for c in 'xyzw'[:dim]), 'v.len()',
                         '"draw=" + MathUtils.random.nextInt()'):
                yield V + str(dim), 'setToRandomDirection()', initial + f'return {expr};'
        for signature, call in [('randomBoolean()', 'randomBoolean()'),
                                ('randomBoolean(float)', 'randomBoolean(0.25f)'),
                                ('randomSign()', 'randomSign()'),
                                ('randomTriangular()', 'randomTriangular()'),
                                ('randomTriangular(float)', 'randomTriangular(7)'),
                                ('randomTriangular(float,float)', 'randomTriangular(-1,8)'),
                                ('randomTriangular(float,float,float)', 'randomTriangular(-1,8,6)')]:
            yield M, signature, reset + f'return MathUtils.{call};'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object randomCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=[0-9])[fL]\b', '', body.replace('var ', 'const '))
            body = body.replace('IllegalArgumentException e', 'e')
            body = body.replace('new byte[11]', '[' + ','.join(['0'] * 11) + ']')
            yield f'function randomCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'randomCase{i}()'
