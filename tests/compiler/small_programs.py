#!/usr/bin/env python3
"""Programs so small that the library functions they need are linked for one rare use
only. Longer programs hide such gaps. The expected text is Node's."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
GENERATOR = 'const G = Object.getPrototypeOf(function* () {}).constructor;\n'
PROGRAMS = {
    'array as prototype': ('''function A() {}
A.prototype = new Array(1, 2, 3);
const a = new A(); a.length = 2;
let n = 0; a.forEach((x) => { n += x; });
console.log(n);''', '3'),
    'reduce with a text length': ('''function A() {}
A.prototype = Array.of(1, 2);
const a = new A(); a.length = "0";
console.log(a.reduce(() => 5, 1));''', '1'),
    'operators in a generator from text': (
        GENERATOR + 'console.log(G("x", "y", "yield x + y;")(2, 3).next().value);', '5'),
    'objects in a generator from text': (
        GENERATOR + 'console.log(G("x", "yield x + 1;")({ valueOf: () => 4 }).next().value);', '5'),
    'operators in an async function from text': (
        '''const A = Object.getPrototypeOf(async function () {}).constructor;
A("a", "return a - 1")("5").then((v) => console.log(v));''', '4'),
    'boolean target of assign': (
        'console.log(Object.assign(true, { a: 1 }).valueOf());', 'true'),
    'symbol target of assign': (
        'console.log(Object.assign(Symbol("foo"), { a: 1 }).toString());', 'Symbol(foo)'),
    'length of a view made by the engine': (
        'const t = new Uint8Array([5, 1, 4, 2]);\n'
        'console.log(t.length, t.subarray(1, 3).length);', '4 2'),
    'class of the error for too many calls': (
        '''function deep(n) { return n > 0 ? deep(n - 1) + 1 : 0; }
try { deep(1e6); } catch (e) { console.log(typeof e, e instanceof RangeError, e.name); }''',
        'object true RangeError'),
    'method of all objects on a list': (
        'console.log([1].hasOwnProperty(0), "a".hasOwnProperty("length"));', 'true true'),
    'text of a class instance': (
        'class Point { x = 1; }\nconsole.log(String(new Point()));', '[object Object]'),
    'parents of a copied value': (
        'const c = structuredClone(new Map([[1, [2]]]));\n'
        'console.log(c instanceof Map, Array.isArray(c.get(1)));', 'true true'),
    'tag of an iterator without its own': (
        '''const it = [][Symbol.iterator](), p = Object.getPrototypeOf(it);
delete p[Symbol.toStringTag];
console.log(Object.prototype.toString.call(it));''', '[object Iterator]'),
    'comparison with a shift in parentheses': (
        'const i = 1, k = 2;\nconsole.log(i < (2 >> (k)), i < (8 >> (k)));', 'false true'),
    # So long that the compiler leaves out the types of its registers.
    'class with thousands of private fields': (
        'class C {\n' + ''.join(f'#x{i} = {i};\n' for i in range(3200)) +
        't() { return this.#x7 + this.#x3199; }\n}\nconsole.log(new C().t());', '3206'),
    'symbol as a primitive': (
        'console.log(Symbol.iterator[Symbol.toPrimitive]() === Symbol.iterator);', 'true'),
}


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    wrong = []
    with tempfile.TemporaryDirectory(prefix='small-programs-') as temp:
        for number, (name, (source, expected)) in enumerate(PROGRAMS.items()):
            path = Path(temp) / f'p{number}.js'
            path.write_text(source)
            done = subprocess.run([ROOT / 'build/ziran-compile', 'run', path], text=True,
                                  capture_output=True, env=env, timeout=60)
            if done.stdout.strip() != expected:
                wrong.append((name, done.stdout, done.stderr[:300]))
    assert not wrong, wrong
    print(f'PASS {len(PROGRAMS)} small programs')


main()
