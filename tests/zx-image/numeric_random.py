#!/usr/bin/env python3
"""Random numeric programs against Node: typed TypeScript and the same program as
untyped JavaScript, interpreted and as native binaries.

Each program has many functions over 32-bit words, doubles, typed arrays and
Math.imul, with the edges where a word proof or an unboxed double can go wrong:
overflow, -0, NaN, Infinity, values past 2^53, unsigned shifts and negative
indexes. Every output line must equal Node's.

    python3 tests/zx-image/numeric_random.py [--seeds 4] [--functions 30] [--seed N]
    python3 tests/zx-image/numeric_random.py --no-native   # interpreter only
"""
import argparse
import os
import random
import subprocess
import sys

from js_json_adapter import ROOT, run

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


def step(rng):
    template = rng.choice(WORD_STEPS + DOUBLE_STEPS)
    k = rng.randrange(1, 31)
    return template.format(e=rng.choice(['i', 'i * 3', str(constant(rng)), 'a | 0']),
                           c=constant(rng), m=rng.choice([1, 15, 255, 65535]), k=k,
                           k2=32 - k, k3=rng.randrange(2, 9), f=double(rng))


def function(rng, index, typed):
    n = ': number' if typed else ''
    steps = '\n    '.join(step(rng) for _ in range(rng.randrange(2, 7)))
    count = rng.choice([1, 5, 17, 64, 300])
    return f'''function f{index}(a{n}, b{n}){': number[]' if typed else ''} {{
  let h = a | 0, u = a >>> 0, x = b, s = 0;
  const arr = new Int32Array(16), fa = new Float64Array(8), b8 = new Uint8Array(8);
  for (let i = 0; i < {count}; i++) {{
    {steps}
  }}
  return [h, u, x, s, arr[3], fa[2], b8[5]];
}}'''


INPUTS = ['0, 0.5', '-7, 1e300', '2147483647, -0', '-2147483648, NaN', '4294967297, -Infinity',
          '9007199254740993, 2.5']


def program(seed, functions, typed):
    rng = random.Random(seed)
    parts = [function(rng, i, typed) for i in range(functions)]
    show = ('const show = (v: number): string => Object.is(v, -0) ? "-0" : String(v);'
            if typed else 'const show = (v) => Object.is(v, -0) ? "-0" : String(v);')
    calls = [f'console.log("f{i}", {inputs!r}, f{i}({inputs}).map(show).join(" "));'
             for i in range(functions) for inputs in INPUTS]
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
            run('build/ziran-compile', 'build', str(source), '-o', str(image))
            compare(f'seed {seed} {source.suffix} interpreted', expected,
                    run('build/ziran-run', str(image)))
            if not args.no_native:
                binary = source.with_suffix(f'.{source.suffix[1:]}.bin')
                subprocess.run([str(ROOT / 'build/ziran-compile'), 'build', str(source),
                                '--target', 'native', '-o', str(binary)], cwd=ROOT, env=env,
                               check=True, capture_output=True, timeout=600)
                native = subprocess.run([str(binary)], capture_output=True, text=True,
                                        check=True, timeout=120).stdout
                compare(f'seed {seed} {source.suffix} native', expected, native)
        print(f'PASS seed {seed}: {args.functions} functions, {len(expected.splitlines())} lines')


if __name__ == '__main__':
    sys.exit(main())
