#!/usr/bin/env python3
"""A method called through a declared type gets its object as `this`, as in Node.

The TypeScript program and the same program without its types run on the runner,
as a native program and on the web runner."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
WEB = '''
import fs from "node:fs";
import { decode } from "./src/zx/format.ts";
import { installReader } from "./src/zx/reader.ts";
import reader from "./tools/web/zx-reader.wasm";
import { Runtime } from "./src/platform/web/runtime.ts";
installReader(reader);
const program = decode(fs.readFileSync(process.argv[2]));
const write = (text, kind) => process.stdout.write(kind === "line" ? text + "\\n" : text);
await new Runtime(program, { write }).start();
'''
PROGRAM = '''
interface Named { label(): string }
type Base = { focus(): string };
interface Ref<T> { current: T | null }
interface Maybe { name: string; go?(): string }
interface Adder { base: number; add(a: number, b?: number): number }
const lines: string[] = [];
const base: Base & { name: string } = { name: "l", focus() { return this.name; } };
const named: Named & { title: string } = { title: "t", label() { return this.title + "!"; } };
const plain: Named = named;
const absent = [undefined, named] as (Named | undefined)[];
const list: Named[] = [named, { title: "u", label() { return this.title + "?"; } } as Named & { title: string }];
const ref: Ref<Base> = { current: base };
class Dog { name = "dog"; speak() { return "I am " + this.name; } }
const dog: { speak(): string } = new Dog();
function free(this: any): string { return String(this.name); }
const field: { name: string; run: () => string } = { name: "h", run: free as any };
const arrow: { name: string; run: () => string } = { name: "a", run: () => "arrow" };
const maybe: Maybe = { name: "o", go() { return this.name; } };
const none: Maybe = { name: "n" };
const adder: Adder = { base: 10, add(a, b = 5) { return this.base + a + b; } };
const text: { name: string; toString(): string } = { name: "x", toString() { return "text " + this.name; } };
const key: "focus" = "focus";
const next = () => { adder.base++; return 1; };
lines.push(base.focus(), named.label(), plain.label());
lines.push(String(absent[0]?.label()), String(absent[1]?.label()));
for (const item of list) lines.push(item.label());
lines.push(list[1].label(), ref.current!.focus(), String(ref.current?.focus()));
lines.push(dog.speak(), field.run(), arrow.run());
lines.push(String(maybe.go?.()), maybe.go!(), String(none.go?.()), base[key]());
lines.push(String(adder.add(1)), String(adder.add(1, 2)), String(adder.add(next(), next())));
lines.push(String(adder.add(...([1, 2] as [number, number]))), text.toString());
/* The method is read before an argument replaces it. */
const swap: { name: string; run(value: unknown): string } = { name: "s", run() { return this.name + 1; } };
lines.push(swap.run(swap.run = function (this: any) { return this.name + 2; }), swap.run(0));
/* Recursion through a method. */
interface Tree { value: number; children: Tree[]; sum(): number }
const tree = (value: number, children: Tree[]): Tree => ({
  value, children, sum() { let all = this.value; for (const child of this.children) all += child.sum(); return all; },
});
let chain = tree(1, []);
for (let i = 0; i < 100; i++) chain = tree(1, [chain]);
lines.push(String(chain.sum()));
try { (none as any).go(); } catch (error) { lines.push(String(error instanceof TypeError)); }
console.log(lines.join("\\n"));
'''


def run(*args, **options):
    return subprocess.run([str(a) for a in args], cwd=ROOT, check=True, timeout=300, stdout=subprocess.PIPE,
                          env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), **options).stdout


def main():
    with tempfile.TemporaryDirectory(prefix='method-receiver-') as temp:
        work = Path(temp)
        typed, script = work / 'typed.ts', work / 'script.mjs'
        typed.write_text(PROGRAM)
        script.write_bytes(run('node', '-e', 'process.stdout.write(require("node:module")'
                               '.stripTypeScriptTypes(require("node:fs").readFileSync(0, "utf8")))',
                               input=PROGRAM.encode()))
        expected = run('node', script)
        web = work / 'web.mjs'
        run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
            '--target=es2022', '--loader:.wasm=binary', '--log-level=warning',
            '--outfile=' + str(web), input=WEB.encode())
        for source in (typed, script):
            image, native = work / 'app.zx', work / 'app'
            run(ROOT / 'build/ziran-compile', 'build', source, '-o', image)
            assert run(ROOT / 'build/ziran-run', image) == expected, source.name
            assert run('node', web, image).strip() == expected.strip(), source.name + ' on the web'
            run(ROOT / 'build/ziran-compile', 'build', source, '--target', 'native', '-o', native)
            assert run(native) == expected, source.name + ' native'
    print('PASS methods get their object through interfaces, unions, optional calls and refs')


if __name__ == '__main__':
    main()
