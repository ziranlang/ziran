#!/usr/bin/env python3
"""`export * from` in TypeScript and JavaScript: values, types, conflicts and own names."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}

TYPED = {
    'c.ts': '''export const same = 1;
export const own = "c";
export class Box {
  constructor(public v: number) {}
  get(): number { return this.v; }
}
export interface Shape { side: number }
export type Id = string | number;
export default 9;
''',
    # An enum beside an import, in a file that is read for its types, stopped the compiler.
    'd.ts': '''export const same = 2;
export const [x, { y }] = [3, { y: 4 }] as const;
export { Box } from "./c.ts";
export enum Color { Red, Blue }
''',
    'a.ts': 'export * from "./c.ts";\nexport * from "./d.ts";\nexport const own = "a";\n',
    'top.ts': 'export * from "./a.ts";\nexport * as inner from "./d.ts";\n',
    'named.ts': 'export { Box } from "./c.ts";\n',
    'main.ts': '''import { own, x, y, Box, Color, inner } from "./top.ts";
import type { Shape, Id } from "./top.ts";
import * as all from "./top.ts";
import type { Box as Named } from "./named.ts";
const shape: Shape = { side: 5 };
const id: Id = "q";
const box: Named = new Box(6);
console.log(own, x, y, box.get(), shape.side, id, Color.Blue, inner.same,
  "same" in all, "default" in all);
''',
    'conflict.ts': 'import { same } from "./top.ts";\nconsole.log(same);\n',
    'default.ts': 'import nine from "./top.ts";\nconsole.log(nine);\n',
}
PLAIN = {
    'c.js': 'export const same = 1, own = "c";\nexport class Box { get() { return 6; } }\n'
            'export default 9;\n',
    'd.js': 'export const same = 2;\nexport { Box } from "./c.js";\n'
            'export function f({ z }) { return z; }\n',
    'top.js': 'export * from "./c.js";\nexport * from "./d.js";\nexport let own = "a";\n',
    'main.js': '''import { own, Box, f } from "./top.js";
import * as all from "./top.js";
console.log(own, new Box().get(), f({ z: 7 }), Object.keys(all).sort().join());
''',
}


def compile_file(source):
    image = source.with_suffix('.zx')
    return image, subprocess.run([str(ROOT / 'build/ziran-compile'), 'build', str(source), '-o',
                                  str(image)], env=ENV, text=True, capture_output=True)


def expect(folder, name, output):
    image, built = compile_file(folder / name)
    assert built.returncode == 0, (name, built.stderr)
    ran = subprocess.run([str(ROOT / 'build/ziran-run'), str(image)], env=ENV, text=True,
                         capture_output=True)
    assert ran.stdout == output, (name, ran.stdout, ran.stderr)


def check_deferred(folder):
    sources = {
        'live.js': """console.log('loaded');
export let x = 1;
export function inc() { x++; }
export const then = 3;
export default 7;""",
        'unused.js': 'import defer * as ns from "./live.js"; console.log("entry");',
        'read.js': """import defer * as ns from './live.js';
import defer * as other from './live.js';
console.log(ns === other, typeof ns, ns.then === undefined, ns[Symbol.toStringTag]);
console.log(ns.x);
other.inc();
console.log(ns.x, Object.keys(ns).join(), ns.default);
console.log(Object.getPrototypeOf(ns) === null, Object.isExtensible(ns));""",
        'reflect.js': """import defer * as ns from './live.js';
console.log(Reflect.set(ns, 'x', 2), Reflect.has(ns, 'then'), ns[Symbol.iterator]);
console.log('missing' in ns);
const desc = Object.getOwnPropertyDescriptor(ns, 'x');
console.log(desc.value, desc.writable, desc.enumerable, desc.configurable);
console.log(Reflect.defineProperty(ns, 'x', {value: 1}), Reflect.defineProperty(ns, 'x', {value: 2}));
console.log(Reflect.deleteProperty(ns, 'x'), Reflect.deleteProperty(ns, 'missing'));""",
        'failure.js': 'console.log("once"); throw {}; export const x = 0;',
        'retry.js': """import defer * as ns from './failure.js';
let first;
try { ns.x; } catch (error) { first = error; }
try { ns.x; } catch (error) { console.log(typeof first, error === first); }""",
        'ordinary.js': 'import defer, * as ns from "./live.js"; console.log(defer, ns.then);',
        'first.js': 'console.log("first");',
        'second.js': 'console.log("second");',
        'mixed.js': """import defer * as later from './second.js';
import './first.js';
import * as eager from './second.js';
console.log(eager === later, later.missing);""",
        'wait.js': 'export const ready = await Promise.resolve(9); console.log("ready");',
        'after.js': 'import {ready} from "./wait.js"; console.log("after"); export const x = ready;',
        'transitive.js': 'import defer * as ns from "./after.js"; console.log("entry"); console.log(ns.x);',
        'busy.js': """import defer * as self from './busy.js';
import defer * as other from './indirect.js';
try { self.any; } catch (e) { console.log(e instanceof TypeError); }
try { other.any; } catch (e) { console.log(e instanceof TypeError); }""",
        'indirect.js': 'import "./first.js"; import "./busy.js";',
        'dynamic.js': """import defer * as ns from './live.js';
const other = await import.defer('./live.js');
console.log(ns === other, other.then);
console.log(other.x);
ns.inc();
console.log(other.x);""",
        'dynamic-wait.js': """console.log('start');
const ns = await import.defer('./after.js');
console.log('resolved');
console.log(ns.x);""",
        'dynamic-missing.js': """let request;
try { request = import.defer('./absent.js'); } catch { console.log('sync'); }
try { await request; } catch (error) { console.log(error instanceof TypeError); }""",
        'computed.js': """import defer * as same from './live.js';
const name = { [Symbol.toPrimitive](hint) { console.log(hint); return './sub/../live.js'; } };
const ns = await import.defer(name, {with: {}});
console.log(same === ns);
console.log(ns.x);""",
        'abrupt.js': """const reason = {};
const name = {toString() { console.log('convert'); throw reason; }};
function options() { console.log('options'); return {}; }
const request = import.defer(name, options());
try { await request; } catch (error) { console.log(error === reason); }""",
        'computed-options.js': """const mod = await import.defer('./live.js', {with: {}});
console.log('resolved', mod.default);
const reason = {};
try { await import.defer('./live.js', {get with() { throw reason; }}); }
catch (e) { console.log(e === reason); }
const path = './unlinked.js';
try { await import.defer(path); } catch (e) { console.log(e instanceof TypeError); }""",
        'field.js': """import defer * as ns from './live.js';
class A { constructor() { return ns; } }
const key = 'x';
class B extends A { [key] = 10; }
try { new B(); } catch (e) { console.log(e instanceof TypeError); }""",
        'field-own.js': """class Parent { set x(v) { console.log('setter'); } }
class Child extends Parent { x = 7; y; }
const child = new Child();
const desc = Object.getOwnPropertyDescriptor(child, 'x');
console.log(desc.value, desc.writable, desc.enumerable, desc.configurable);
console.log(Object.hasOwn(child, 'y'));""",
        'field-private.js': """import defer * as ns from './live.js';
class Marker extends function (x) { return x; } {
  #mark = 1;
  static has(obj) { return #mark in obj; }
}
try { new Marker(ns); } catch (e) { console.log(e instanceof TypeError); }
console.log(Marker.has(ns));
const closed = Object.preventExtensions({});
try { new Marker(closed); } catch (e) { console.log(e instanceof TypeError); }
console.log(Marker.has(closed));
const plain = {};
console.log(new Marker(plain) === plain, Marker.has(plain));""",
        'field-order.js': """class Marker {
  #mark = Object.preventExtensions(this);
}
try { new Marker(); } catch (e) { console.log(e instanceof TypeError); }
class Parent { static set x(v) { console.log('setter'); } }
class Child extends Parent { static x = 8; }
console.log(Child.x);""",
        'field-repeat.js': """class Marker extends function (obj) { return obj; } {
  constructor(obj) { super(obj); }
  #method() {}
  static has(obj) { return #method in obj; }
}
const obj = {};
new Marker(obj);
try { new Marker(obj); } catch (e) { console.log(e instanceof TypeError); }
const closed = Object.freeze({});
try { new Marker(closed); } catch (e) { console.log(e instanceof TypeError); }
console.log(Marker.has(obj), Marker.has(closed));""",
        'gate.js': """export const open = Promise.withResolvers();
export const entered = Promise.withResolvers();""",
        'cycle-a.js': """import {open, entered} from './gate.js';
import './cycle-b.js';
console.log('suspend');
entered.resolve();
await open.promise;
console.log('resume');""",
        'cycle-b.js': "import './cycle-a.js'; console.log('back');",
        'cycle-lazy.js': "import './cycle-b.js'; console.log('lazy'); export const x = 7;",
        'cycle-reader.js': "import defer * as ns from './cycle-lazy.js'; console.log(ns.x);",
        'release.js': "import {open} from './gate.js'; console.log('release'); open.resolve();",
        'read-cycle.js': "import './cycle-reader.js'; import './release.js';",
        'cycle-entry.js': """import {entered} from './gate.js';
const pending = import('./cycle-a.js');
await entered.promise;
await Promise.all([pending, import('./read-cycle.js')]);
console.log('finished');""",
        'reject-a.js': """import {open, entered} from './gate.js';
import './reject-b.js';
entered.resolve();
await open.promise;
throw entered;""",
        'reject-b.js': "import './reject-a.js';",
        'reject-lazy.js': "import './reject-b.js'; console.log('unexpected');",
        'cycle-reject.js': """import {open, entered} from './gate.js';
const first = import('./reject-a.js');
await entered.promise;
const other = import.defer('./reject-lazy.js');
open.resolve();
for (const request of [first, other]) {
  try { await request; } catch (error) { console.log(error === entered); }
}
try { await import('./reject-b.js'); } catch (error) { console.log(error === entered); }""",
        'broken-leaf.js': "import './absent.js'; console.log('leaf');",
        'broken-parent.js': """import './first.js';
import defer * as ns from './broken-leaf.js';
console.log('parent');""",
        'missing-indirect.js': """let pending;
try { pending = import('./broken-parent.js'); } catch { console.log('synchronous'); }
console.log('requested');
try { await pending; } catch (e) { console.log(e instanceof TypeError); }
try { await import.defer('./broken-parent.js'); } catch (e) { console.log(e instanceof TypeError); }
console.log('finished');""",
        'missing-static.js': """import('./broken-parent.js');
import defer * as unused from './broken-parent.js';""",
        'invalid-dep.js': 'export const value = ;',
        'invalid-entry.js': 'import defer * as unused from "./invalid-dep.js";',
    }
    for name, text in sources.items():
        (folder / name).write_text(text + '\n')
    expect(folder, 'unused.js', 'entry\n')
    expect(folder, 'read.js', 'true object true Deferred Module\nloaded\n1\n2 default,inc,x 7\ntrue false\n')
    expect(folder, 'reflect.js', 'false false undefined\nloaded\nfalse\n1 true true false\ntrue false\nfalse true\n')
    expect(folder, 'retry.js', 'once\nobject true\n')
    expect(folder, 'ordinary.js', 'loaded\n7 3\n')
    expect(folder, 'mixed.js', 'first\nsecond\nfalse undefined\n')
    expect(folder, 'transitive.js', 'ready\nentry\nafter\n9\n')
    expect(folder, 'busy.js', 'true\ntrue\n')
    expect(folder, 'dynamic.js', 'true undefined\nloaded\n1\n2\n')
    expect(folder, 'dynamic-wait.js', 'start\nready\nresolved\nafter\n9\n')
    expect(folder, 'dynamic-missing.js', 'true\n')
    expect(folder, 'computed.js', 'string\ntrue\nloaded\n1\n')
    expect(folder, 'abrupt.js', 'options\nconvert\ntrue\n')
    expect(folder, 'computed-options.js', 'loaded\nresolved 7\ntrue\ntrue\n')
    expect(folder, 'field.js', 'loaded\ntrue\n')
    expect(folder, 'field-own.js', '7 true true true\ntrue\n')
    expect(folder, 'field-private.js', 'true\nfalse\ntrue\nfalse\ntrue true\n')
    expect(folder, 'field-order.js', 'true\n8\n')
    expect(folder, 'field-repeat.js', 'true\ntrue\ntrue false\n')
    expect(folder, 'cycle-entry.js', 'back\nsuspend\nrelease\nresume\nlazy\n7\nfinished\n')
    expect(folder, 'cycle-reject.js', 'true\ntrue\ntrue\n')
    expect(folder, 'missing-indirect.js', 'requested\ntrue\ntrue\nfinished\n')
    _, built = compile_file(folder / 'missing-static.js')
    assert built.returncode == 1 and 'broken-leaf.js' in built.stderr and './absent.js' in built.stderr, built.stderr
    _, built = compile_file(folder / 'invalid-entry.js')
    assert built.returncode == 1 and 'invalid-dep.js' in built.stderr, built.stderr


def check_resolution(folder):
    sources = {
        'record.json': '{"count": 42}',
        'record.ts': 'import {count} from "./record.json"; console.log(count);',
        'record.js': 'import data from "./record.json" with {"type":"json",}; console.log(data.count);',
        'named.js': 'import data, {count as n} from "./record.json"; import * as all from "./record.json";'
                    ' export {count} from "./record.json"; console.log(n, data.count, all.default.count);',
        'empty.js': 'import "./c.js" with {}; export * from "./d.js" with {};',
        'attrs.js': 'import * as ns from "./empty.js"\nwith\n{}; console.log(ns.same);',
        'loop.js': 'export {b as a} from "./other.js";',
        'other.js': 'export {a as b} from "./loop.js";',
        'origin.js': 'export const real=3; export {value} from "./via.js";',
        'via.js': 'export {real as value} from "./origin.js";',
        'fault.js': 'import {missing} from "./c.js";',
    }
    for name, text in sources.items():
        (folder / name).write_text(text + '\n')
    for name, output in [('record.js', '42\n'), ('record.ts', '42\n'), ('named.js', '42 42 42\n'), ('attrs.js', '2\n')]:
        expect(folder, name, output)
    # A repeated module is allowed when the requested name reaches a declaration.
    _, built = compile_file(folder / 'origin.js')
    assert built.returncode == 0, built.stderr
    for text, diagnostic in [
            ('export {a} from "./loop.js";', 'module does not export'),
            ('import {count} from "./record.json" with {type:"json"};', 'module does not export count'),
            ('export {count as n} from "./record.json" with {type:"json"};', 'module does not export count'),
            ('import {none} from "./record.json"; console.log(none);', 'record.json does not export none'),
            ('import "./fault.js"; import "./c.js" with {if:"", "other":"x",};', 'module does not export missing'),
            ('import "./c.js" with {if:""};', 'unsupported import attribute'),
            ('import "./c.js" with {type:"nope"};', 'unsupported import type'),
            ('import "./c.js" with {foo:"", "foo":""};', 'TS1117'),
            ('export * from "./c.js" with {foo:"", f\\u006fo:""};', 'TS1117'),
            ('import x from "./c.js" with {type:1};', 'TS1003'),
            ('import "./c.js" with {1:"x"};', 'TS1003')]:
        source = folder / 'bad.js'
        source.write_text(text + '\n')
        _, built = compile_file(source)
        assert built.returncode == 1 and diagnostic in built.stderr, (text, built.stderr)


def main():
    with tempfile.TemporaryDirectory() as name:
        folder = Path(name).resolve()
        for file, text in {**TYPED, **PLAIN}.items():
            (folder / file).write_text(text)
        check_deferred(folder)
        check_resolution(folder)
        expect(folder, 'main.ts', 'a 3 4 6 5 q 1 2 false false\n')
        expect(folder, 'main.js', 'a 6 7 Box,f,own\n')
        for file, missing in ('conflict.ts', 'same'), ('default.ts', 'default'):
            _, built = compile_file(folder / file)
            assert built.returncode and f'does not export {missing}' in built.stderr, (
                file, built.stderr)
    print('star exports PASS')


if __name__ == '__main__':
    main()
