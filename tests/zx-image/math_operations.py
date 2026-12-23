#!/usr/bin/env python3
"""Math functions that compile to arithmetic give Node's results.

The first program calls each of them with every special Number, as a typed
value, as an integer, next to a constant and as a value of unknown type. The
others replace a function of Math in the ways a program can, or pass Math on;
then every call has to reach the replacement."""
import json
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMPILER = Path(os.environ.get('ZIRAN_COMPILER', ROOT / 'build/ziran-compile'))
UNARY = 'floor ceil trunc sqrt abs round sign fround clz32'.split()
BINARY = 'imul min max'.split()
CONSTANTS = ['0', '-0', '1', '-1', '3', '-7', '0.5', '-0.5', '2147483648', '4294967295',
             '-2147483649', '1e300', 'NaN', 'Infinity', '-Infinity']
VALUES = """[0, -0, 1, -1, 2, -2, 3, 7, 0.5, -0.5, 1.5, -1.5, 2.5, -2.5, 0.49999999999999994,
  -0.49999999999999994, 0.2, -0.2, 0.7, -0.7, 5e-324, -5e-324, 2.2250738585072014e-308,
  1.401298464324817e-45, 7.006492321624085e-46, 1.1754943508222875e-38, 0.1, 16777217,
  3.4028234663852886e38, 3.4028235677973366e38, 1e39, 255, 256, 65535, 65536, 2147483647,
  2147483648, 2147483649, -2147483647, -2147483648, -2147483649, 4294967295, 4294967296,
  4294967297, -4294967295, -4294967296, 4503599627370495.5, -4503599627370495.5,
  4503599627370497, 9007199254740991, 9007199254740992, 9007199254740994, -9007199254740991,
  1e21, 1e300, -1e300, 1.7976931348623157e308, Infinity, -Infinity, NaN]"""
SHOW = """
const show = (x: number): string => Object.is(x, -0) ? '-0' : String(x);
const line = (name: string, parts: number[]): void => console.log(name + ' ' + parts.map(show).join(' '));
"""


def results():
    text = [SHOW, f'const values: number[] = {VALUES};\n']
    for name in UNARY:
        text.append(f"""
function {name}Typed(x: number): number {{ return Math.{name}(x); }}
function {name}Word(x: number): number {{ return Math.{name}(x | 0) + Math.{name}(x >>> 0); }}
function {name}Any(x: any): number {{ return Math.{name}(x); }}
function {name}Loop(x: number): number {{ let r = x; for (let i = 0; i < 3; i++) r = Math.{name}(r) + i; return r; }}
line('{name} typed', values.map((x) => {name}Typed(x)));
line('{name} word', values.map((x) => {name}Word(x)));
line('{name} any', values.map((x) => {name}Any(x)));
line('{name} loop', values.map((x) => {name}Loop(x)));
""")
    for name in BINARY:
        text.append(f"""
function {name}Typed(x: number, y: number): number {{ return Math.{name}(x, y); }}
function {name}Word(x: number, y: number): number {{
  return Math.{name}(x | 0, y | 0) + Math.{name}(x >>> 0, y >>> 0) + Math.{name}(x | 0, y >>> 0) + Math.{name}(x & 255, y >>> 1);
}}
function {name}Any(x: any, y: any): number {{ return Math.{name}(x, y); }}
for (const x of values) {{
  line('{name} typed ' + show(x), values.map((y) => {name}Typed(x, y)));
  line('{name} word ' + show(x), values.map((y) => {name}Word(x, y)));
  line('{name} any ' + show(x), values.map((y) => {name}Any(x, y)));
}}
""")
        for constant in CONSTANTS:
            text.append(f"line('{name} {constant}', values.map((x: number) => Math.{name}(x, {constant})));\n"
                        f"line('{constant} {name}', values.map((x: number) => Math.{name}({constant}, x)));\n")
    text.append("""
for (const x of values) line('three', values.map((y) => Math.max(x, y, 1) + Math.min(x, 1, y, 2)));
line('one', values.map((x) => Math.max(x) + Math.min(x)));
line('none', [Math.max(), Math.min()]);
line('spread', [Math.max(...values.slice(0, 20)), Math.min(...values.slice(0, 20), -9)]);
line('nested', values.map((x) => Math.max(0, Math.min(255, Math.round(Math.abs(x) * 1.5)))));
line('constants', [Math.PI, Math.E, Math.LN2, Math.LN10, Math.LOG2E, Math.LOG10E, Math.SQRT2, Math.SQRT1_2]);
line('mapped', [1.5, -2.5].map(Math.floor));
const order: string[] = [];
const told = (name: string, value: any): any => ({ valueOf() { order.push(name); return value; } });
const seen = (name: string, value: any): any => { order.push('make ' + name); return told(name, value); };
line('order', [Math.max(seen('a', 1), seen('b', '7'), seen('c', null)), Math.imul(seen('d', 3), seen('e', 5.9)), Math.floor(seen('f', '2.5'))]);
console.log(order.join(', '));
for (const odd of [undefined, null, true, '', ' 12 ', '0x1f', 'x', [], [4], {}, new Date(5)] as any[]) {
  line('odd', [Math.floor(odd), Math.abs(odd), Math.max(odd, 3), Math.min(1, odd), Math.imul(odd, 3), Math.clz32(odd), Math.sign(odd)]);
}
for (const bad of [1n, Symbol('s')] as any[]) {
  for (const run of [() => Math.floor(bad), () => Math.max(1, bad), () => Math.imul(bad, 1), () => Math.clz32(bad)]) {
    try { console.log(run()); } catch (error) { console.log((error as Error).name); }
  }
}
const maybe = { list: [2.5, 3.5] as number[], text: 'abc' };
line('missing', [Math.floor(maybe.list[1]!), Math.floor(maybe.list[7]!), Math.max(maybe.list[9]!, 1)]);
line('chain', [Math.floor(2.5)?.valueOf(), (Math.floor(2.5) as number | undefined)?.toFixed(1).length ?? 0]);
""")
    return {'main.ts': ''.join(text)}


CALLS = """
export const calls = (): string => [Math.floor(2.5), Math.max(1, 2), Math.imul(3, 4), Math.abs(-1)].join(' ');
"""
REPLACEMENTS = {
    'assigned': 'Math.floor = () => 70;',
    'cast': '(Math as any).max = (): number => 71;',
    'index': "(Math as any)['imul'] = (): number => 72;",
    'computed': "const name: string = ['a', 'bs'].join(''); (Math as any)[name] = (): number => 73;",
    'defined': "Object.defineProperty(Math, 'floor', { value: () => 74, configurable: true });",
    'assign': "Object.assign(Math, { max: () => 75 });",
    'alias': 'const M: any = Math; M.imul = (): number => 76;',
    'passed': 'const change = (space: any): void => { space.abs = (): number => 77; }; change(Math);',
    'global': '(globalThis as any).Math.floor = (): number => 78;',
    'deleted': "delete (Math as any).max; try { console.log(calls()); } catch (error) { console.log((error as Error).name); } Math.max = () => 79;",
    'read': 'const { floor, max } = Math; const half = Math.floor; console.log(floor(3.5), max(1, 9), half(4.5));',
}


def replacement(change):
    return {'calls.ts': CALLS,
            'main.ts': f"import {{ calls }} from './calls';\nconsole.log(calls());\n{change}\n"
                       "console.log(calls(), Math.floor(9.5), Math.max(3, 4), Math.imul(5, 6), Math.abs(-8));\n"}


UNTYPED = {'main.js': """
const values = [0, -0, 1.5, -1.5, 2147483649, NaN, '7', undefined, null, { valueOf() { return 2.5; } }];
for (const x of values) {
  console.log(Math.floor(x), Math.round(x), Math.abs(x), Math.sign(x), Math.fround(x), Math.clz32(x),
    Math.imul(x, 3), Math.min(x, 1, 2), Math.max(x, 0), Object.is(Math.max(x, -0), -0));
}
"""}
UNTYPED_CHANGE = {'main.js': """
const before = Math.floor(2.5);
Math.floor = () => 5;
console.log(before, Math.floor(2.5), Math.ceil(2.5));
"""}


def run(command, **options):
    done = subprocess.run([str(x) for x in command], capture_output=True, text=True,
                          timeout=300, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), **options)
    if done.returncode:
        sys.exit(f"{' '.join(map(str, command))}\n{done.stdout[-3000:]}{done.stderr[-3000:]}")
    return done.stdout


def bundle(work):
    """The browser's runner as one file for Node."""
    path = Path(work) / 'run-image.mjs'
    run([ROOT / 'node_modules/.bin/esbuild', 'tests/zx-image/run-image.ts', '--bundle', '--platform=node',
         '--format=esm', '--target=node22', '--loader:.wasm=binary', '--log-level=error',
         '--define:__ZIRAN_PRECOMPILED_IMAGE__=false', f'--outfile={path}'], cwd=ROOT)
    return path


def check(item, web):
    name, files = item
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        for path, text in files.items():
            (work / path).write_text(text)
        source = work / ('main.ts' if 'main.ts' in files else 'main.js')
        for path in work.glob('*.ts'):  # Node needs the extension
            (work / 'node').mkdir(exist_ok=True)
            (work / 'node' / path.name).write_text(path.read_text().replace("'./calls'", "'./calls.ts'"))
        entry = work / 'node/main.ts' if source.suffix == '.ts' else source
        if source.suffix == '.js':
            (work / 'package.json').write_text(json.dumps({'type': 'module'}))
        else:
            (work / 'node/package.json').write_text(json.dumps({'type': 'module'}))
        expected = run(['node', '--experimental-transform-types', '--no-warnings', entry])
        image = work / 'main.zx'
        run([COMPILER, 'build', source, '-o', image])
        run([COMPILER, 'build', source, '--target', 'native', '-o', work / 'main'])
        for host, output in (('interpreter', run([ROOT / 'build/ziran-run', image])),
                             ('native', run([work / 'main'])),
                             ('web', run(['node', web, image]))):
            if output != expected:
                pairs = zip(expected.splitlines(), output.splitlines())
                wrong = [f'  {a[:300]}\n  {b[:300]}' for a, b in pairs if a != b][:4]
                sys.exit(f'{name}, {host}: expected and received\n' + '\n'.join(wrong) +
                         f'\n{len(expected.splitlines())} and {len(output.splitlines())} lines')
        linked = 'imul' in ' '.join(f['name'] for f in json.loads(
            run([COMPILER, 'inspect', image, '--details']))['functionTable'])
    return name, len(expected.splitlines()), linked


def main():
    programs = {'results': results(), 'untyped': UNTYPED, 'untyped change': UNTYPED_CHANGE,
                'kept': replacement('')}
    programs.update({name: replacement(text) for name, text in REPLACEMENTS.items()})
    with tempfile.TemporaryDirectory() as directory, ThreadPoolExecutor(4) as pool:
        web = bundle(directory)
        done = list(pool.map(lambda item: check(item, web), programs.items()))
    assert not dict((name, linked) for name, _, linked in done)['kept'], 'Math is linked for nothing'
    print(f'PASS {len(done)} programs, {sum(lines for _, lines, _ in done)} lines as in Node, interpreted, native and in the web runner')


if __name__ == '__main__':
    main()
