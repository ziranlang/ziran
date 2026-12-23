#!/usr/bin/env python3
"""Loops against Node, interpreted and as native binaries: reads and writes of
elements of every typed array kind, and random loops whose variables hold
numbers, objects, texts and nothing in turn. Native code keeps the numbers of a
loop out of the frame, so every way in and out of it must bring the same value.

    python3 tests/zx-image/loop_values.py [--seeds 3] [--seed N] [--functions 40]
"""
import argparse
import os
import random
import subprocess
import sys

from js_json_adapter import ROOT, run
from numeric_random import COMPILER, compare

KINDS = ['Int8Array', 'Uint8Array', 'Uint8ClampedArray', 'Int16Array', 'Uint16Array', 'Int32Array',
         'Uint32Array', 'Float32Array', 'Float64Array']

VALUES = '''const values = [0, -0, 1, -1, 0.5, 1.5, 2.5, 253.5, 254.5, 255.5, 254.50001, -0.5, -0.4,
  0.49999999999999994, 127, 128, -128, -129, 255, 256, 32767, 32768, -32768, -32769, 65535, 65536,
  2147483647, 2147483648, -2147483648, -2147483649, 4294967295, 4294967296, -4294967297, 1e10, -1e10,
  9007199254740993, 9223372036854775807, -9223372036854775808, 1e19, -1e19, 1.5e300, -1e300, NaN,
  Infinity, -Infinity, 0.1, 16777217, 3.4028235e38, 3.4028236e38, 1e-45, 1e-46, 5e-324];
const show = (v) => Object.is(v, -0) ? "-0" : String(v);
const list = (v) => { const out = []; for (let i = 0; i < v.length; i++) out.push(show(v[i])); return out.join(" "); };
'''

ELEMENTS = '''{
  const put = (from) => { const to = new KIND(from.length); for (let i = 0; i < from.length; i++) to[i] = from[i]; return to; };
  const sum = (v) => { let s = 0; for (let i = 0; i < v.length; i++) s += v[i] * (i + 1); return s; };
  const twist = (v) => {
    let s = 0, last = 0, h = 7;
    for (let i = 0; i < v.length; i++) {
      v[i] += 0.75; last = v[i]++; h = Math.imul(h, 31) + v[i] | 0;
      s = s + (last < 5 ? last : v[i] - 1); const r = (v[i] = last * 3); s -= r;
    }
    return [s, last, h].map(show).join();
  };
  const odd = (v) => {
    let out = "";
    const at = [-1, -0, 0, 0.5, 1, 1.0000000000000002, NaN, Infinity, -Infinity, 4294967295, 4294967296, 1e300, 3, 4, 5];
    for (let i = 0; i < at.length; i++) { out += String(v[at[i]]) + ","; v[at[i]] = i + 40; }
    return out + list(v) + Object.keys(v).length;
  };
  const views = () => {
    const whole = new KIND(12), part = new KIND(whole.buffer, 2 * KIND.BYTES_PER_ELEMENT, 5), tail = whole.subarray(9);
    for (let i = 0; i < part.length; i++) part[i] = i * 21;
    for (let i = 0; i < tail.length; i++) tail[i] = part[i + 1] + 1;
    const raw = new Uint8Array(whole.buffer); let h = 0;
    for (let i = 0; i < raw.length; i++) h = Math.imul(h ^ raw[i], 16777619) >>> 0;
    return [list(whole), list(part), list(tail), h].join("|");
  };
  const detached = () => {
    const v = new KIND(8); let seen = "", sum = 0;
    for (let i = 0; i < 8; i++) {
      v[i] = i + 1; sum += v[i] === undefined ? 100 : v[i];
      if (i === 4) structuredClone(v.buffer, { transfer: [v.buffer] });
      seen += String(v[1]) + v.length;
    }
    return seen + sum;
  };
  const resized = () => {
    const size = KIND.BYTES_PER_ELEMENT, buffer = new ArrayBuffer(4 * size, { maxByteLength: 8 * size });
    const v = new KIND(buffer), fixed = new KIND(buffer, 0, 4); let seen = "";
    for (let i = 0; i < 8; i++) {
      v[i] = i + 1; fixed[i] = i + 2; seen += [v[i], fixed[i], v.length, fixed.length].join() + " ";
      if (i === 2) buffer.resize(8 * size);
      if (i === 5) buffer.resize(2 * size);
    }
    return seen;
  };
  const v = put(values); console.log("KIND", list(v)); console.log(show(sum(v)), twist(v), list(v));
  console.log(odd(put([1, 2, 3, 4])), views(), detached(), resized());
}
'''

OTHERS = '''const each = (v, x) => {
  let s = "", n = 0;
  for (let i = 0; i < 3; i++) { s += String(v[i]) + ";"; n += 1; try { v[i] = x; } catch (e) { s += "!"; } s += String(v[i]) + ","; }
  return s + n;
};
class Mine extends Uint8Array {}
for (const v of [[1, 2], [1, , 3], "abc", { 0: 5, length: 1 }, new Float64Array(2), new BigInt64Array(3),
    new Uint8Array(new SharedArrayBuffer(3)), Object.freeze([1, 2, 3]), new Proxy([1, 2, 3], {}), new Mine(2)]) {
  let r = "";
  for (const x of [1.5, "7", null, -3, 300]) { try { r += each(v, x) + " "; } catch (e) { r += e.name + " "; } }
  console.log(r);
}
const named = new Uint8Array(3); named["1"] = 5; named["01"] = 6; named.name = "n";
console.log(named["1"], named["01"], named.name, named["-0"], each(named, 1));
'''

PRELUDE = '''let out = "", lines = 0, n0 = 3;
const label = (v) => typeof v === "function" ? "fn" : typeof v === "string" ? "s" + v.length : v;
const brief = (v) => v && typeof v === "object" ? "o" : typeof v === "function" ? "g" : Object.is(v, -0) ? "-0" : String(v);
const show = (v) => Object.is(v, -0) ? "-0" : typeof v === "function" ? "f" + show(v()) : v && typeof v === "object"
  ? (Array.isArray(v) ? "[" + v.slice(0, 9).map(brief).join() + "]" : "{" + brief(v.n) + "}") : typeof v + String(v);
const log = (...v) => { if (lines++ < 60) out += v.map(show).join(" ") + ";"; };
const add = (x, y) => x + y, inc = (x) => { n0 = (n0 + 1) % 9; return x + 1; };
const held = [], keep = (f) => { held.push(f); if (held.length > 5) held.shift(); return f; };
let junk = [];
const made = () => { for (let n = 0; n < 40; n++) junk.push({ n, s: "s" + n }); if (junk.length > 4000) junk = []; return junk.length; };
'''


class Mixed:
    """Writes functions whose loops use every kind of value."""

    def __init__(self, seed):
        self.rng = random.Random(seed)

    def pick(self, *choices):
        return self.rng.choice(choices)

    def number(self, depth=2):
        if not depth or self.rng.random() < .3:
            return self.pick('a', 'b', 'c', 'i', 'j', '1', '2', '0.5', '-3', '7', 'p.n', 'list[i & 7]', 'list.length',
                             't.length', 'words[i & 3]', 'fs[j & 7]', 'k(i)', 'n0')
        x, y = self.number(depth - 1), self.number(depth - 1)
        return self.pick(f'({x} + {y})', f'({x} - {y})', f'({x} * {y})', f'({x} % {self.pick(3, 7, 1000)})',
                         f'({x} | 0)', f'({x} & {y})', f'({self.test(depth - 1)} ? {x} : {y})', f'Math.floor({x})',
                         f'Math.min({x}, {y})', f'Math.imul({x}, {y})', f'add({x}, {y})', f'Math.abs({x})', f'inc({x})')

    def test(self, depth=1):
        x, y = self.number(depth), self.number(depth)
        return self.pick(f'{x} < {y}', f'{x} >= {y}', f'{x} === {y}', 'q', '!r', f'(q && {x} > {y})',
                         'typeof r === "number"', 'r === null', 'q === undefined', f'(r || {x} < 5)')

    def any(self):
        x = self.number(1)
        return self.pick('null', 'undefined', x, f'"x" + label({x})', f'{{ n: {x} }}', 'p', 'q', 'r', 'list', 'true',
                         'false', '[a, b]', '(() => a)', 't', 'q ?? r', 'r || q', 'q && a')

    def statement(self, depth):
        n, v = self.number, self.pick('a', 'b', 'c')
        choices = [lambda: f'{v} = {n()};'] * 7 + [
            lambda: f'{v} += {n(1)};', lambda: f'{v} = {v} - 1;', lambda: f'made(); {v} = {v} + 1;',
            lambda: f'{self.pick("q", "r")} = {self.any()};', lambda: f'p = {{ n: {n(1)}, m: {self.any()} }};',
            lambda: f'p.n = {n()};', lambda: f'list[{self.pick("i", "j", "a")} & 7] = {n()};',
            lambda: f'if (list.length < 30) list.push({n(1)});', lambda: f'words[{n(1)} & 3] = {n()};',
            lambda: f'fs[{n(1)} & 7] = {n()};', lambda: f'log(q, r, {v});', lambda: f'r = keep(() => {n(1)});',
            lambda: f't = (t + {self.pick("label(q)", "label(r)", n(1), chr(34) + "z" + chr(34))}).slice(-20);',
            lambda: f'try {{ if ({self.test()}) throw {self.any()}; {v} = {n(1)}; }} catch (e) {{ q = e; {v} = {n(1)}; }}',
            lambda: f'if ({self.test()}) {self.pick("break", "continue")};',
            lambda: f'switch ({n(1)} & 3) {{ case 0: {v} = {n(1)}; break; case 1: q = {self.any()}; default: {v} = {n(1)}; }}']
        if depth:
            choices += [
                lambda: f'if ({self.test()}) {{ {self.body(depth - 1)} }} else {{ {self.body(depth - 1)} }}',
                lambda: f'for (let y = 0; y < {self.pick(1, 3, 5)}; y++) {{ j = y; {self.body(depth - 1)} }}']
        return self.rng.choice(choices)()

    def body(self, depth):
        return ' '.join(self.statement(depth) for _ in range(self.rng.randrange(1, 5)))

    def program(self, functions):
        parts = [PRELUDE]
        for f in range(functions):
            second = ''
            if self.rng.random() < .5:
                second = f'for (let w = 0; c < 5; w++) {{ if (w > 60) break; {self.body(1)} c = c + 1; }}'
            parts.append(f'''function f{f}(a, b, x) {{
  let c = 0, i = 0, j = 0, q = x, r = null, t = "", p = {{ n: 1 }};
  const list = [1, 2.5, -0, 4, 5, 6, 7, 8], words = new Int32Array(4), fs = new Float64Array(8), k = (v) => v * 2;
  for (i = {self.pick(0, 1, -3)}; i < {self.pick(3, 9, 40)}; i++) {{ {self.body(2)} }}
  {self.pick('', 'log(p, q, r);', 'r = null; q = 5;')}
  {second}
  return [a, b, c, i, j, p, q, r, t, list, words[0], words[3], fs[2]].map(show).join(" ");
}}''')
        parts.append('for (const [a, b, x] of [[1, 2, null], [-0, 1e300, { n: 5 }], [2147483647, -7.5, "s"], [NaN, 3, 4]]) {')
        parts += [f'  out = ""; lines = 0; n0 = 3; try {{ console.log("f{f}", f{f}(a, b, x), out); }} '
                  f'catch (e) {{ console.log("f{f}", e.name, out); }}' for f in range(functions)]
        return '\n'.join(parts + ['}']) + '\n'


def check(name, text):
    source = ROOT / f'build/loop-values-{name}.js'
    source.write_text(text)
    expected = subprocess.run(['node', '--input-type=module'], input=text, capture_output=True, text=True,
                              check=True, timeout=60).stdout
    image, binary = source.with_suffix('.zx'), source.with_suffix('.bin')
    run(COMPILER, 'build', str(source), '-o', str(image))
    compare(f'{name} interpreted', expected, run('build/ziran-run', str(image)))
    env = dict(os.environ, ZIRAN_CLANG=os.environ.get('ZIRAN_CLANG', '/usr/bin/clang-19'))
    subprocess.run([COMPILER, 'build', str(source), '--target', 'native', '-o', str(binary)], cwd=ROOT, env=env,
                   check=True, capture_output=True, timeout=600)
    compare(f'{name} native', expected,
            subprocess.run([str(binary)], capture_output=True, text=True, check=True, timeout=60).stdout)
    print(f'PASS {name}: {len(expected.splitlines())} lines')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seeds', type=int, default=3)
    parser.add_argument('--seed', type=int, help='run only this seed')
    parser.add_argument('--functions', type=int, default=40)
    args = parser.parse_args()
    if args.seed is None:
        check('elements', VALUES + ''.join(ELEMENTS.replace('KIND', kind) for kind in KINDS) + OTHERS)
    for seed in [args.seed] if args.seed is not None else range(1, args.seeds + 1):
        check(f'seed-{seed}', Mixed(seed).program(args.functions))


if __name__ == '__main__':
    sys.exit(main())
