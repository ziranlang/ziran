"""Check the permutation, unused capacity, and shared RNG position after array operations."""

import re

PACKAGE = 'com.badlogic.gdx.utils.'
TYPES = ('IntArray', 'FloatArray', 'ByteArray', 'ShortArray', 'CharArray', 'BooleanArray', 'LongArray', 'Array')


def fixtures():
    for name in TYPES:
        owner = PACKAGE + name
        constructor = 'Array<Object>' if name == 'Array' else name
        cast = {'ByteArray': '(byte)', 'ShortArray': '(short)', 'CharArray': '(char)'}.get(name, '')
        values = [cast + str(i) for i in (17, 41, 9, 84, 1, 31)]
        if name == 'BooleanArray':
            values = ['true', 'false', 'true', 'true', 'false', 'false']
        elif name == 'Array':
            values = ['"one"', '"two"', 'null', '"four"', '"five"', '"six"']
        elif name == 'FloatArray':
            values[1] = '-4.25f'
        promote = '(int)' if name == 'CharArray' else ''
        for seed, size in ((1, 0), (2, 1), (42, 6), (-9, 6)):
            init = f'MathUtils.random.setSeed({seed}); var a = new {constructor}(false, 9); '
            init += ''.join(f'a.add({v}); ' for v in values[:size])
            yield owner, 'random()', init + f'return {promote}a.random();'
            yield owner, 'random()', init + 'a.random(); return "draw=" + MathUtils.random.nextInt();'
            start = init + f'a.items[8] = {values[0]}; var storage = a.items; a.shuffle(); '
            yield owner, 'shuffle()', start + 'return storage == a.items && a.size == ' + str(size) + ';'
            yield owner, 'shuffle()', start + 'return "draw=" + MathUtils.random.nextInt();'
            for i in range(size):
                yield owner, 'shuffle()', start + f'return {promote}a.get({i});'
            yield owner, 'shuffle()', start + f'return {promote}a.items[8];'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object arrayRandomCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'\((byte|short|int|char)\)', '', body).replace('var ', 'const ')
            body = body.replace('new Array<Object>', 'new GdxArray').replace('-4.25f', '-4.25')
            yield f'function arrayRandomCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'arrayRandomCase{i}()'
