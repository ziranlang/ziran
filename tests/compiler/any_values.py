#!/usr/bin/env python3
"""Values of type any: what the checker accepts and refuses, against tsc, and what the
programs then compute, against Node.

    python3 tests/compiler/any_values.py
"""
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/zx-image'))

from loop_shapes import SHOW, compare  # noqa: E402

GIVEN = 'declare const a: any, all: any[], n: number, s: string;\n'

# Expressions that take an any.
TAKES = '''new Uint8Array(a)
new Int8Array(a)
new Uint8ClampedArray(a)
new Int16Array(a)
new Uint16Array(a)
new Int32Array(a)
new Uint32Array(a)
new Float32Array(a)
new Float64Array(a)
new BigInt64Array(a)
new BigUint64Array(a)
new Uint8Array(a, 0, 4)
new Uint8Array(a, a, a)
new ArrayBuffer(a)
new DataView(a)
new DataView(a, 1, a)
new Array(a)
new Array(a, a)
new Array<number>(a)
Array(a)
new Map(a)
new Map<string, number>(a)
new Set(a)
new Set<number>(a)
new Date(a)
new RegExp(a)
Uint8Array.from(a)
Uint8Array.from(a, a)
Uint8Array.of(a, a)
Array.from(a)
Array.from([1], a)
Array.from([1], a)[0]!
["1", "2"].map(Number as any)
["1", "2"].filter(Boolean as any)
["1", "2"].filter(Boolean as any)[0]!.length
[1, 2].map(a)
[1, 2].map<string>(a)[0]!.length
[1, 2].map(a.f)
[1, 2].map(all[n])
[1, 2].forEach(a)
[1, 2].reduce(a)
[1, 2].reduce(a, 0)
[1, 2].reduceRight(a, 1)
[1, 2].sort(a)
[1, 2].toSorted(a)
[1, 2].find(a)
[1, 2].findIndex(a)
[1, 2].findLast(a)
[1, 2].some(a)
[1, 2].every(a)
[1, 2].flatMap(a)
all.map(a)
new Uint8Array(4).map(a)
new Uint8Array(4).set(a)
new Uint8Array(4).set(a, 1)
new Map<string, number>().forEach(a)
new Set<number>().forEach(a)
"ab".replace("a", a)
new Uint8Array(s)
new Float64Array({})
new Array<number>(s)
[1, 2].map(s)
[1, 2].map((x: string) => x)
[1, 2].sort(n)
[1].forEach(5)
["1", "2"].map(Number as any)[0]!.length'''

# Bodies that write to an any and read it again.
WRITES = '''(b: any) { let t = 1; b[0] = "q"; t *= b[0]; return t; }
(b: any) { b[n] = { a: 1 }; delete b[0].b; b[0].b = 1; }
(b: any) { b.x = { a: 1 }; b.x.b = 2; delete b.x.a; b.x.c.d = 3; }
() { let v: any = "q"; v = 5; let t = 1; t *= v; v = "q"; t *= v; v.foo = 1; }
() { let v: any; v = { a: 1 }; v.b = 2; return v.c - 1; }
(b: any[]) { b[0] = "q"; let t = 2; t -= b[0]; t = t * b[0]; b[0].x = 1; return t; }
(r: { p: any }) { r.p = "q"; let t = 3; t *= r.p; r.p.z = 1; return t; }
(r: { p?: any }) { r.p = 1; r.p.z = 2; return r.p * 2; }
(r: { p?: any }) { return r.p.z + r.p(1) + new r.p(2); }
(r: { p?: any }) { const { p } = r; return p.x * p; }
(o?: any) { return o.x; }
(o: Partial<{ a: any }>) { o.a.b = 1; return o.a.x; }
(m: Map<string, any>) { return m.get("a").x + all.at(0).x + all.find((x) => x).x + all.pop().y; }
(v: any | undefined, w: any | null) { v = 5; w = 5; return v.x + w.y; }
(b: any, i: number) { b[i] = null; return b[i].x; }
(b: any) { b.f = (x: number) => x; b.f("text"); return new b.f(); }
(m: Record<string, any>) { m.a = "x"; m["b"] = "y"; return m.a * m["b"]; }
(m: { [k: string]: any }) { m.a = 5; m.a.foo = 1; m["b"] = "s"; m["b"].foo = m.b * 2; }
(v: any) { v -= 1; v.foo = 1; v++; v.foo = 1; return v.length; }
(b: any) { b.x -= 1; b.x.foo = 1; b[0]++; b[0].foo = 1; b[0] *= 2; return b[0].length; }
(r: { p: any }) { r.p ||= 5; r.p.foo = 2; r.p ??= "s"; r.p.foo = 1; r.p &&= 1; return r.p.foo * 2; }
(v: any) { [v] = [5]; v.foo = 1; ({ v } = { v: "s" }); return v.foo * v; }
(b: any[]) { [b[0]] = [5]; b[0].foo = 1; for (b[1] of [1, 2]) b[1].foo = 1; return b; }
(b: any) { b[1] = []; b[1].foo = 1; b[1] = () => 1; b[1].foo = 2; b[1](4, 5); return new b[1](1, 2); }
(v: any) { if (typeof v === "string") { v = 5; v.foo = 1; } return v; }
(b: any) { if (typeof b[0] === "string") { b[0] = 5; b[0].foo = 1; } return b; }
(b: any) { if (typeof b.x === "number") { b.x = "s"; b.x.foo = 1; b.x *= 2; } return b; }
(r: { p: any }) { if (typeof r.p === "string") { r.p.length; r.p = 5; r.p.foo = 1; } return r; }
(b: any) { if (b.a) b[0] = 5; else b[0] = "s"; return b[0].foo * b[0]; }
(b: any) { while (b[0] !== 5) { b[0] = "s"; if (b[0].foo) b[0] = { a: 1 }; } return b[0].foo; }
(b: any) { const { x, y = 1 } = b; x.foo = 1; y.foo = 2; const [p, q = "s"] = b; return x * y * p * q; }
() { let r = a.f(1); r = 5; r.foo = 1; r = "s"; return r * 2; }
() { let data = JSON.parse("{}"); data = { a: 1 }; data.b = 2; return data; }
() { for (let x of all) { x = 5; x.foo = 1; } }
() { let { q } = a; q = 5; q.foo = 1; return q; }
(o: any, k: string, y: symbol) { o[k] = 5; o[k].foo = 1; o[y] = "s"; o[y].foo = 1; }
(o: any) { o.a = o.b = 5; o.a.foo = 1; o.b.foo = 1; const v = (o.c = 5); return v; }
() { let v; v = 5; v = "s"; return v.length; }
() { let v = null; v = 5; v = "s"; return v.length; }
() { let v = null; if (a) v = { x: 1 }; else v = { x: 2 }; return v.x; }
() { const v = []; v[0] = 5; v.push("s"); const w: number | string | undefined = v[0]; return w; }
(o: any) { const v = (o.c = 5); return v.foo; }
() { let v; v = 5; v.foo = 1; }
() { let v = null; v = 5; return v.foo; }
() { let v = null; v.x = 1; }
(v: unknown) { v = 5; return v * 2; }
(r: { p: unknown }) { r.p = 5; return r.p * 2; }
(r: { p: string | number }) { r.p = 5; r.p.length; }
(b: (string | number)[]) { b[0] = "s"; return b[0] * 2; }
(v: any) { if (typeof v === "string") { v.foo = 1; } }
(b: any) { if (typeof b[0] === "string") { b[0].foo = 1; } }
() { const v = []; v[0] = 5; v[0].foo = 1; }
(b: number[]) { b[0] = 5; b[0].foo = 1; }'''

# Whole modules.
WHOLE = '''export let v: any = 1; v = 5; v.foo = 1;
export let v = null; v = null;
let v = null; v = 5; v = "s"; export const w = v.length;
let v: any; export const f = () => v.x; v = 5; v.foo = 1;
export class K { v: any; #p: any = 1; go() { this.v = 5; this.v.foo = 1; this.#p = "s"; this.#p.foo = 1; return this.v * this.#p; } }
export class K { static s: any; go() { K.s = "s"; K.s.foo = 1; return K.s * 2; } }
export const f = (...xs: any) => { xs[0] = 5; xs[0].foo = 1; return xs; };
export function f(this: any) { this.x = 5; this.x.foo = 1; this[0] = "s"; return this.x * this[0]; }'''

RUNS = '''const list: any = [3, 1, 2], two: any = "2", none: any = undefined, bytes: any = new Uint8Array([1, 2, 300]);
const all: any = [Number, Boolean, String, parseInt, (v: any): any => [v, v], 5];
const cases: any[] = [
  () => new Uint8Array(two), () => new Uint8Array(none), () => new Uint8Array(list), () => new Uint8Array(bytes), () => new Uint8Array(null as any), () => new Uint8Array({ length: 2, 0: 7 } as any), () => new Uint8Array(bytes.buffer, 1 as any), () => new Uint8Array(list, 1 as any, 1 as any), () => new Uint8Array(new Set([4, 5]) as any), () => new Uint8Array(2.9 as any),
  () => new Float64Array(list), () => new Float64Array(two), () => new Int16Array(["1", "x"] as any), () => new Uint8ClampedArray([300, -5, 1.5] as any), () => new Float32Array([0.1] as any), () => new Uint32Array([-1] as any), () => new Int8Array([200] as any), () => new Uint16Array([-1] as any), () => new Int32Array(3 as any),
  () => new Array(3 as any).length, () => new Array("3" as any), () => new Array(none), () => new Array(list).length, () => attempt(() => new Array(1.5 as any)), () => attempt(() => new Array(-1 as any)), () => Array(2 as any).length,
  () => [...new Map([[1, 2]] as any)].join(), () => new Map(none).size, () => attempt(() => new Map([1] as any)), () => [...new Set("abca" as any)].join(), () => attempt(() => new Set(5 as any)),
  () => ["1", "2"].map(all[0]), () => ["1", "", "2"].filter(all[1]), () => [1, 2].map(all[2]), () => ["10", "10", "10"].map(all[3]), () => [1, 2].flatMap(all[4]), () => [1, 2].map(all[4]), () => attempt(() => [1].map(all[5])), () => attempt(() => [1].filter(none)), () => attempt(() => [1].forEach(none)), () => attempt(() => [1, 2].reduce(null as any)), () => [1, 2, 3].reduce(((x: any, y: any): any => x * 10 + y) as any), () => [1, 2, 3].reduceRight(((x: any, y: any): any => x + "" + y) as any, "s" as any), () => [3, 1, 2].sort(none), () => [3, 1, 2].sort(((x: any, y: any): any => y - x) as any), () => attempt(() => [3, 1].sort(5 as any)), () => [3, 1].toSorted(none), () => [1, 2].find(all[1]), () => [0, 1].findIndex(all[1]), () => [0, 1].some(all[1]), () => [0, 1].every(all[1]), () => Array.from([1, 2], all[2]), () => new Uint8Array([1, 2]).map(((v: any): any => v * 200) as any), () => attempt(() => new Uint8Array(2).map(none)), () => Uint8Array.from(list, ((v: any): any => v + 1) as any), () => { const v = new Uint8Array(4); v.set(list, 1); return v; },
  () => { const b: any = new Uint8Array(2); b[0] = 300; b[1] = "7"; return [b[0], b[1], b[0] === 300, b[1] + b[0], typeof b[1]]; }, () => { const b: any = new Uint8ClampedArray(2); b[0] = 300; let t = 2; t *= b[0]; return t; },
  () => { const b: any = {}; Object.defineProperty(b, "x", { get: () => "got", set: () => { } }); b.x = 5; return [b.x, b.x + 1, typeof b.x]; }, () => { const b: any = Object.defineProperty([], 0, { get: () => "got", set: () => { } }); b[0] = 5; return [b[0], b[0] + 1, b[0] * 2]; },
  () => { const r: { p: any } = Object.defineProperty({}, "p", { get: () => "7", set: () => { } }) as any; r.p = 5; return [r.p, r.p + 1, r.p * 2, typeof r.p]; }, () => { const b: any = Object.defineProperty({}, "x", { get: () => 0, set: () => { } }); b.x ||= 5; return [b.x, b.x + 1]; },
  () => { const b: any = []; let t = 3; b[0] = "4"; t *= b[0]; t -= b[0]; return [t, b[0] + 1]; }, () => { let v: any = "a"; v = 5; const w = v + 1; v = "b"; return [w, v + 1, v * 1]; }, () => { const b: any = [{ a: 1 }]; b[0] = { a: 1, b: 2 }; delete b[0].b; return Object.keys(b[0]).join(); },
  () => { let v = null; v = 5; const w = v * 2; v = "s"; return [w, v.length]; }, () => { let v = undefined; v = 5; return v * 2; }, () => { let v = null; if (list) v = { x: 1 }; else v = { x: 2 }; return v.x; }, () => { const { x, y = 1 } = { x: "s" } as any; return [x, y]; }, () => { const o: { a?: any } = {}; o.a = { x: 1 }; o.a.y = 2; return Object.keys(o.a).join(); },
];
for (let i = 0; i < cases.length; i++) { const run = cases[i]; console.log(i, attempt(run), attempt(run)); }
'''


def sources():
    for expression in TAKES.split('\n'):
        yield expression, f'{GIVEN}export function f() {{ const v = {expression}; return v; }}\n'
    for body in WRITES.split('\n'):
        yield body, f'{GIVEN}export function f{body}\n'
    for whole in WHOLE.split('\n'):
        yield whole, f'{GIVEN}{whole}\n'


def computes(text):
    source = ROOT / 'build/any-values.ts'
    image, binary = source.with_suffix('.zx'), source.with_suffix('.bin')
    source.write_text(text)

    def output(*command):
        return subprocess.run(command, cwd=ROOT, check=True, stdout=subprocess.PIPE, text=True,
                              timeout=600).stdout

    expected = output('node', '--no-warnings', source)
    output('build/ziran-compile', 'build', source, '-o', image)
    compare('any values interpreted', expected, output('build/ziran-run', image))
    output('build/ziran-compile', 'build', source, '--target', 'native', '-o', binary)
    compare('any values native', expected, output(binary))
    for file in source, image, binary:
        file.unlink()
    print(f'PASS any values: {len(expected.splitlines())} programs as in Node')


def main():
    cases = list(sources())
    with tempfile.TemporaryDirectory() as folder:
        files = []
        for i, (_, text) in enumerate(cases):
            files.append(Path(folder, f'case{i}.ts'))
            files[-1].write_text(text)
        output = subprocess.run(
            [ROOT / 'node_modules/.bin/tsc', '--noEmit', '--strict', '--target', 'esnext', '--lib',
             'esnext', '--pretty', 'false', '--ignoreConfig', *files],
            capture_output=True, text=True, cwd=folder).stdout
        refused = {int(i) for i in re.findall(r'case(\d+)\.ts\(\d+,\d+\): error', output)}
        assert 0 < len(refused) < len(cases) / 2, output[:2000]

        def ours(file):
            return subprocess.run([ROOT / 'build/ziran-compile', 'check', file],
                                  capture_output=True, text=True)

        with ThreadPoolExecutor(4) as pool:
            results = list(pool.map(ours, files))
    wrong = []
    for i, ((text, _), result) in enumerate(zip(cases, results)):
        assert result.returncode in (0, 1), (text, result.returncode, result.stderr)
        if (result.returncode != 0) != (i in refused):
            wrong.append(f'{text}\n  tsc {"refuses" if i in refused else "accepts"} it, '
                         f'ours: {result.stderr.strip()[-160:] or "accepted"}')
    assert not wrong, '\n'.join(wrong)
    print(f'PASS any values: {len(cases)} cases as in tsc, {len(refused)} of them refused')
    computes(SHOW + RUNS)


if __name__ == '__main__':
    sys.exit(main())
