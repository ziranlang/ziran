#!/usr/bin/env python3
"""An array pattern on a value of any type takes its elements like Node does.

Untouched arrays are read directly. Iterators, holes, accessors and a replaced next
method still run every step, in order, with and without types, interpreted and native."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = r'''
const log: any[] = [];
function gen(n: number, name: string): any { let i = 0; return { [Symbol.iterator]() { log.push(name + " open"); return this; }, next() { log.push(name + " next"); return i < n ? { value: i++, done: false } : { value: 99, done: true }; }, return() { log.push(name + " return"); return {}; } }; }
{ const [a, b] = gen(5, "x"); log.push(a, b); } { const [a, b, c] = gen(1, "y"); log.push(a, b, c); } { const [, a, ...r] = gen(4, "z"); log.push(a, r.join()); }
const holes: any = [1, , 3]; { const [a, b, c, d = 7] = holes; log.push(a, b, c, d); } { const [a, ...r] = holes; log.push(r.length, 0 in r, 1 in r); }
{ const [a, b] = "a\u{1F600}" as any; log.push(a, b); } { const [[k, v], ...r] = new Map([["p", 1], ["q", 2]]) as any; log.push(k, v, r.length); }
const live: any = [1, 2]; { const [a, b = 0, c = live.push(8), d] = live; log.push(a, b, c, d); } const u: any = [undefined, 5]; { const [a = 3, b] = u; log.push(a, b); } { const [, , x] = [1, 2, 3] as any; log.push(x); }
const got: any = [1, 2, 3]; Object.defineProperty(got, 1, { get() { log.push("getter"); return 22; } }); { const [a, b, c] = got; log.push(a, b, c); } { const [...r] = got; log.push(r.join()); }
let p: any = 1, q: any = 2; [p, q] = [q, p] as any; log.push(p, q); const o: any = {}; [o.a, o["b"], ...o.c] = [1, 2, 3, 4] as any; log.push(JSON.stringify(o));
for (const bad of [5, null, {}] as any[]) try { const [a] = bad; log.push(a); } catch (e: any) { log.push(e.constructor.name); }
try { [(null as any).x] = gen(3, "t"); } catch (e: any) { log.push(e.constructor.name); }
const proto = Object.getPrototypeOf([][Symbol.iterator]()), next = proto.next; proto.next = function (this: any) { log.push("patched"); return next.call(this); }; { const [a, ...r] = live; log.push(a, r.length); } proto.next = next;
const own: any = [1, 2]; own[Symbol.iterator] = function* () { yield "own"; }; { const [a, b] = own; log.push(a, b); }
{ const list: number[] = [1, 2, 3]; const [a, ...r] = list, [, , , ...none] = list, [b = 4, ...[c, ...d]] = list; r.push(9); log.push(a, r.join(), none.length, b, c, d.join(), list.length, Object.keys(r).join()); }
{ const wide: number[] = Array.from({ length: 100000 }, (_, i) => i); const [a, ...r] = wide; log.push(a, r.length, r[99998]); }
console.log(log.map(String).join(" "));
'''


def run(*args, **options):
    return subprocess.run([str(a) for a in args], check=True, text=True, timeout=300,
                          stdout=subprocess.PIPE, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), **options).stdout


def main():
    compiler = ROOT / 'build/ziran-compile'
    with tempfile.TemporaryDirectory(prefix='array-patterns-') as temp:
        work = Path(temp)
        plain = run('node', '--no-warnings', '-e', 'process.stdout.write(require("node:module")'
                    '.stripTypeScriptTypes(require("node:fs").readFileSync(0, "utf8")))', input=SOURCE)
        (work / 'main.mjs').write_text(plain)
        (work / 'main.ts').write_text(SOURCE)
        expected = run('node', work / 'main.mjs')
        for name in ('main.mjs', 'main.ts'):
            run(compiler, 'build', work / name, '-o', work / 'app.zx')
            actual = run(ROOT / 'build/ziran-run', work / 'app.zx')
            assert actual == expected, (name, expected, actual)
        run(compiler, 'build', work / 'main.ts', '--target', 'native', '-o', work / 'app')
        actual = run(work / 'app')
        assert actual == expected, ('native', expected, actual)
    print('PASS array patterns')


if __name__ == '__main__':
    main()
