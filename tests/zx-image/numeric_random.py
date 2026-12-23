#!/usr/bin/env python3
"""Random numeric programs against Node: typed TypeScript and the same program as
untyped JavaScript, interpreted and as native binaries.

Each program has many functions over 32-bit words, doubles, typed arrays and
Math.imul, with the edges where a word proof or an unboxed double can go wrong:
overflow, -0, NaN, Infinity, values past 2^53, unsigned shifts and negative
indexes. Half of the functions only know numbers. Counters start and end around 2^31, 2^32 and 2^53, and expressions of
integers use every operator. Every output line must equal Node's.

    python3 tests/zx-image/numeric_random.py [--seeds 4] [--functions 30] [--seed N]
    python3 tests/zx-image/numeric_random.py --no-native   # interpreter only
"""
import argparse
import os
import random
import subprocess
import sys

from js_json_adapter import ROOT, run

COMPILER = os.environ.get('ZIRAN_COMPILER', str(ROOT / 'build/ziran-compile'))

WORD_STEPS = [
    'h = (h + {e}) | 0;',
    'h = (h - {e}) | 0;',
    'h = (h * {c}) | 0;',
    'h = Math.imul(h, {c});',
    'h ^= i & {m};',
    'h = (h << {k}) | (h >>> {k2});',
    'h = h >> {k};',
    'h = ~h;',
    'h = (h & {c}) | (i << {k});',
    'arr[i & 15] = h;',
    'h = (h + arr[(i * {k}) & 15]) | 0;',
    'u = (u + (h >>> {k})) >>> 0;',
    'u = Math.imul(u, {c}) >>> 0;',
    'if (h > x) {{ h = (h - 1) | 0; }} else {{ x = -x; }}',
    'h = i % {k3} === 0 ? h + 1 | 0 : h;',
]
DOUBLE_STEPS = [
    'x = x * {f} + i;',
    'x = x / (i + {f});',
    'x = x % {f};',
    'x = Math.floor(x);',
    'x = x - h;',
    'x = x * 0;',
    'x = -x;',
    'x = 0 / x;',
    'fa[i & 7] = x;',
    'x = x + fa[(i + 1) & 7];',
    'x = Math.sqrt(Math.abs(x));',
    's = s * 31 + h;',
    's = s + u / 3;',
    'x = x < {f} ? x + 1.5 : x - 0.25;',
    'b8[i & 7] = h;',
    'x = x + b8[(i + 3) & 7];',
]


def constant(rng):
    return rng.choice([0, 1, 3, 7, 255, 16777619, -1, 0x7fffffff, -0x80000000,
                       2166136261, 65535, 1 << 20, rng.randrange(-1000, 1000)])


def double(rng):
    return rng.choice(['0.5', '1.5', '3', '1e-3', '1e300', '-2.25', '7.5', '0.1',
                       str(rng.randrange(1, 100))])


def integer(rng, depth):
    """An expression over the words and the counter, mostly of whole numbers."""
    if not depth or rng.random() < 0.15:
        return rng.choice(['i', 'i', 'h', 'u', '(h & 255)', '(u >>> 24)', '(i & 7)', '(h >>> 1)',
                           str(constant(rng)), str(rng.randrange(1, 40)), '-0', 's'])
    a, b = integer(rng, depth - 1), integer(rng, depth - 1)
    k = rng.choice([1, 2, 3, 7, 10, 26, 1000, 65536, 2147483647, 4294967295, -3])
    return rng.choice([f'({a} + {b})', f'({a} - {b})', f'({a} * {b})', f'({a} % {k})', f'({a} % {b})',
                       f'({a} + {k})', f'({a} * {k})', f'({a} / {k})', f'(-({a}))', f'Math.floor({a} / {k})',
                       f'Math.trunc({a} / {k})', f'Math.floor({a})', f'Math.min({a}, {b})',
                       f'Math.max({a}, {k})', f'Math.abs({a})', f'Math.imul({a}, {b})',
                       f'({a} < {b} ? {a} : {b})', f'({a} | 0)', f'({a} >>> 0)', f'({a} & {b})'])


def loop(rng):
    start = rng.choice([0, 0, 0, 1, -5, 2147483640, 4294967290, -2147483650, 9007199254740900])
    count, by = rng.choice([1, 5, 17, 64, 300]), rng.choice([1, 1, 1, 2, 3])
    end = start + (count if start in (0, 1, -5) else 20) * by
    up = f'i += {by}' if by > 1 else rng.choice(['i++', '++i', 'i += 1', 'i = i + 1'])
    down = f'i -= {by}' if by > 1 else rng.choice(['i--', 'i = i - 1'])
    return rng.choice([f'for (let i = {start}; i < {end}; {up})', f'for (let i = {start}; {end} > i; {up})',
                       f'for (let i = {start}; i <= {end}; {up})',
                       f'for (let i = {end}; i > {start}; {down})',
                       f'for (let i = {end}; i >= {start}; {down})'])


def step(rng):
    if rng.random() < 0.35:
        e = integer(rng, 3)
        return rng.choice([f'h = {e} | 0;', f'u = {e} >>> 0;', f'x = {e};', f's = s + {e};', f'h ^= {e};',
                           f'if ({e} < {integer(rng, 2)}) s = s + 1;', f'if ({e} >= {integer(rng, 1)}) h = ~h;',
                           f'if ({e} - {integer(rng, 1)} === 0) x = x + 1;'])
    template = rng.choice(WORD_STEPS + DOUBLE_STEPS)
    k = rng.randrange(1, 31)
    return template.format(e=rng.choice(['i', 'i * 3', str(constant(rng)), 'a | 0']),
                           c=constant(rng), m=rng.choice([1, 15, 255, 65535]), k=k,
                           k2=32 - k, k3=rng.randrange(2, 9), f=double(rng))


def function(rng, index, typed):
    n = ': number' if typed else ''
    steps = '\n    '.join(step(rng) for _ in range(rng.randrange(2, 7)))
    words = rng.choice(['Int32Array', 'Int32Array', 'Uint32Array', 'Int16Array', 'Uint16Array'])
    floats = rng.choice(['Float64Array', 'Float64Array', 'Float32Array'])
    small = rng.choice(['Uint8Array', 'Int8Array', 'Uint8ClampedArray'])
    return f'''function f{index}(a{n}, b{n}){': number[]' if typed else ''} {{
  let h = a | 0, u = a >>> 0, x = b, s = 0;
  const arr = new {words}(16), fa = new {floats}(8), b8 = new {small}(8);
  {loop(rng)} {{
    {steps}
  }}
  return [h, u, x, s, arr[3], fa[2], b8[5]];
}}'''


PURE_STEPS = [
    's = (s + ((i / {k3}) | 0)) | 0;',
    'h = (h + ((h / {k3}) >>> {k})) | 0;',
    'if (i % {k3} === {j}) continue;',
    'if (i % {k3} === {j}) { x = x + i / {k3}; } else { s = s - i % {k3}; }',
    'x = 1 / ((i - {j}) % {k3});',
    'u = u % 2 === 0 ? u / 2 : 3 * u + 1;',
    'if (u > 4503599627370496) u = u % 1000003;',
    's = (s * 16807) % 2147483647;',
    's = s % {k3} + i;',
    'x = (x + {j}) % 360;',
    'h = (i / -{k3}) | 0;',
    'u = i / {k3};',
    'if (s > 1e15 || s < -1e15) break;',
    's = s * {k3} - i;',
    'for (let j = {j}; j < {k3} + 3; j++) { s = s + ((i * j) & 63); if (s % 11 === 5) break; }',
    'for (let j = i; j > i - {k3}; j = j - 2) { x = j % {k3}; h = h ^ j; }',
]


def pure(rng, index, typed):
    """A function that only knows numbers, so its loops have no element to reach."""
    n = ': number' if typed else ''
    steps = []
    while len(steps) < rng.randrange(1, 6):
        made = step(rng) if rng.random() < 0.4 else rng.choice(PURE_STEPS)
        if '[' not in made:
            for name, value in ('k3', rng.randrange(1, 9)), ('k', rng.randrange(0, 31)), ('j', rng.randrange(0, 5)):
                made = made.replace('{' + name + '}', str(value))
            steps.append(made)
    body = '\n    '.join(steps)
    return f'''function f{index}(a{n}, b{n}){n} {{
  let h = a | 0, u = a >>> 0, x = b, s = 0;
  {loop(rng)} {{
    {body}
  }}
  return {rng.choice(['h', 'u', 'x', 's', 's', 'x + s', 'h - u'])};
}}'''


INPUTS = ['0, 0.5', '-7, 1e300', '2147483647, -0', '-2147483648, NaN', '4294967297, -Infinity',
          '9007199254740993, 2.5']


def program(seed, functions, typed):
    rng = random.Random(seed)
    parts = [function(rng, i, typed) for i in range(functions)]
    parts += [pure(rng, functions + i, typed) for i in range(functions)]
    show = ('const show = (v: number): string => Object.is(v, -0) ? "-0" : String(v);'
            if typed else 'const show = (v) => Object.is(v, -0) ? "-0" : String(v);')
    calls = [f'console.log("f{i}", {inputs!r}, f{i}({inputs}).map(show).join(" "));'
             for i in range(functions) for inputs in INPUTS]
    calls += [f'console.log("f{i}", {inputs!r}, show(f{i}({inputs})));'
              for i in range(functions, 2 * functions) for inputs in INPUTS]
    return '\n'.join(parts + [show] + calls) + '\n'


def compare(label, expected, actual):
    if actual == expected:
        return
    for number, (want, got) in enumerate(zip(expected.splitlines(), actual.splitlines())):
        if want != got:
            raise AssertionError(f'{label}: line {number + 1}\n  Node: {want}\n  ZX:   {got}')
    raise AssertionError(f'{label}: {len(actual.splitlines())} lines, Node {len(expected.splitlines())}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seeds', type=int, default=4)
    parser.add_argument('--seed', type=int, help='run only this seed')
    parser.add_argument('--functions', type=int, default=30)
    parser.add_argument('--no-native', action='store_true')
    args = parser.parse_args()
    seeds = [args.seed] if args.seed is not None else range(1, args.seeds + 1)
    env = dict(os.environ, ZIRAN_CLANG=os.environ.get('ZIRAN_CLANG', '/usr/bin/clang-19'))
    for seed in seeds:
        js = ROOT / f'build/numeric-random-{seed}.js'
        js.write_text(program(seed, args.functions, False))
        expected = subprocess.run(['node', str(js)], capture_output=True, text=True,
                                  check=True, timeout=120).stdout
        for typed in (True, False):
            source = ROOT / f'build/numeric-random-{seed}.{"ts" if typed else "js"}'
            source.write_text(program(seed, args.functions, typed))
            image = source.with_suffix(f'.{source.suffix[1:]}.zx')
            run(COMPILER, 'build', str(source), '-o', str(image))
            compare(f'seed {seed} {source.suffix} interpreted', expected,
                    run('build/ziran-run', str(image)))
            if not args.no_native:
                binary = source.with_suffix(f'.{source.suffix[1:]}.bin')
                subprocess.run([COMPILER, 'build', str(source),
                                '--target', 'native', '-o', str(binary)], cwd=ROOT, env=env,
                               check=True, capture_output=True, timeout=600)
                native = subprocess.run([str(binary)], capture_output=True, text=True,
                                        check=True, timeout=120).stdout
                compare(f'seed {seed} {source.suffix} native', expected, native)
        print(f'PASS seed {seed}: {2 * args.functions} functions, {len(expected.splitlines())} lines')


if __name__ == '__main__':
    sys.exit(main())
