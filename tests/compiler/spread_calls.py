#!/usr/bin/env python3
"""Spread arguments of built-in functions, methods and constructors.

The forms print the same as in Node, with types and without, on the runner and
as a native program. Lists of any length are refused where TypeScript does."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SETUP = '''const some = new Set([1, 2]), pairs = new Map([["a", 1]]), text = "a-a", nums = [7, 8];
function* make() { yield 3; yield 1; }
class Own { *[Symbol.iterator]() { yield 5; yield 6; } }
const pair = ["11", 2] as [string, number], range = [1, 2] as [number, number];
const more: [string, number] = ["b", 2];
'''
FORMS = '''new Array(...some).length
new Array(...make()).join()
String.fromCharCode(...new Set([65, 66]))
String.fromCodePoint(65, ...nums).length
String.raw({ raw: ["x", "y", "z"] }, ...nums)
Array.of(...some, 9).join()
Array.of(..."ab").join()
[0].concat(...[[1], [2, 3]]).join()
[1, 2, 3].splice(...range).join()
[1, 2, 3].splice(0, 1, ...some).join()
[1, 2, 3].slice(...range).join()
[1, 2, 3].indexOf(...([3] as [number]))
nums.push(...new Own())
Object.assign({}, ...[{ a: 1 }, { b: 2 }]).b
Object.keys(...([{ q: 1 }] as [object])).join()
new Date(...([2020, 1, 1] as [number, number, number])).getFullYear()
new Error(...(["m"] as [string])).message
new RangeError(...["n"]).message
parseInt(...pair)
Math.pow(...range)
Math.max(...some, ...make())
Number(...nums)
text.replace(...(["a", "b"] as [string, string]))
text.padEnd(5, ...["*"])
text.concat(...["b", "c"])
new Map([...pairs, more]).size
new Map([more, more]).get("b")
new Map([...pairs, ["c", 3]]).get("c")
new Set(...[[1, 1]]).size
JSON.stringify(...([[1], null, 1] as [number[], null, number])).length'''.splitlines()
REFUSED = '''new Date(...nums)
parseInt(...nums)
[1].splice(...nums)
Object.assign(...nums)
text.at(...nums)
text.replace(...nums)
[1].indexOf(...nums)
Math.pow(...nums)
Math.pow(...([1] as [number]))
String.raw({ raw: ["a"] }, ...nums).foo
text.concat(...nums)
String.fromCodePoint(..."a")'''.splitlines()


def run(*args, check=True, **options):
    return subprocess.run([str(a) for a in args], check=check, text=True, timeout=120,
                          stdout=subprocess.PIPE, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), **options)


def main():
    compiler = ROOT / 'build/ziran-compile'
    with tempfile.TemporaryDirectory(prefix='spread-calls-') as temp:
        work = Path(temp)
        source, script, image = work / 'app.ts', work / 'app.mjs', work / 'app.zx'
        source.write_text(SETUP + ''.join(f'console.log({n}, {form});\n' for n, form in enumerate(FORMS)))
        script.write_text(run('node', '--no-warnings', '-e', 'process.stdout.write(require("node:module")'
                              '.stripTypeScriptTypes(require("node:fs").readFileSync(0, "utf8")))',
                              input=source.read_text()).stdout)
        expected = run('node', script).stdout
        for program in (source, script):
            run(compiler, 'build', program, '-o', image)
            actual = run(ROOT / 'build/ziran-run', image).stdout
            for form, want, got in zip(FORMS, expected.splitlines(), actual.splitlines()):
                assert want == got, (program.name, form, want, got)
            assert actual == expected, program.name
            run(compiler, 'build', program, '--target', 'native', '-o', work / 'app')
            assert run(work / 'app').stdout == expected, program.name + ' native'
        for form in REFUSED:
            source.write_text(SETUP + f'console.log({form});\n')
            result = run(compiler, 'build', source, '-o', image, check=False, stderr=subprocess.STDOUT)
            assert result.returncode and 'TS' in result.stdout, (form, result.stdout)
    print(f'PASS {len(FORMS)} spread calls of built-in functions, {len(REFUSED)} refused')


if __name__ == '__main__':
    main()
