#!/usr/bin/env python3
"""Everything that takes an iterable walks it as Node does, in programs that name nothing else.

An image has the shared parents of its values only where its code can ask for them, so each
source and each use is a program of its own."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
MAP = 'const m = new Map<any, any>([["a", 1], ["b", 2]]);'
SET = 'const s = new Set<any>([5, 6]);'
LIST = 'const l: any[] = [7, 8];'
GENERATOR = 'function* g(): any { yield 3; yield 4; }'
OWN = '''const own: any = { [Symbol.iterator]() {
  let n = 0; return { next: () => ({ value: n, done: n++ > 1 }) }; } };'''
PAIRS = {'m': MAP, 'm.entries()': MAP}
SOURCES = {**PAIRS, 'm.keys()': MAP, 'm.values()': MAP, 's': SET, 's.values()': SET,
           's.entries()': SET, 'l': LIST, 'l.values()': LIST, 'l.entries()': LIST,
           '"a😀b"': '', 'g()': GENERATOR, 'own': OWN}
USES = [
    'console.log(String(Array.from(X as any)));',
    'console.log(String(Array.from(X as any, (v: any, i: number) => String(v) + i)));',
    'console.log(String([...(X as any)]));',
    'function show(...a: any[]) { return a.length + ":" + a[1]; } console.log(show(...(X as any)));',
    'const [x, y, z] = X as any; console.log(String(x), String(y), String(z));',
    'let t = ""; for (const v of X as any) t += v + ";"; console.log(t);',
    'console.log(new Set(X as any).size);',
    'console.log(String(Uint8Array.from(X as any)));',
    'console.log(String(new Uint8Array(X as any)));',
    'Promise.all(X as any).then((v: any) => console.log(String(v)));',
]
PAIR_USES = [
    'console.log(new Map(X as any).get("a"));',
    'console.log((Object.fromEntries(X as any) as any).a);',
]


def run(*command):
    done = subprocess.run([str(c) for c in command], cwd=ROOT, text=True, capture_output=True,
                          timeout=300, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    assert not done.returncode, f'{command}: {done.stdout}{done.stderr}'
    return done.stdout


def check(case):
    number, (source, use), work = case
    text = f'{SOURCES[source]}\n{use.replace("X", source)}\nexport {{}};\n'
    path, image, program = (work / f'{number}{end}' for end in ('.ts', '.zx', ''))
    path.write_text(text)
    run(ROOT / 'build/ziran-compile', 'build', path, '-o', image)
    run(ROOT / 'build/ziran-compile', 'build', path, '--target', 'native', '-o', program)
    expected = run('node', '--no-warnings', '--experimental-strip-types', path)
    found = {'interpreted': run(ROOT / 'build/ziran-run', image), 'native': run(program)}
    return [f'{kind}: {output!r}, not {expected!r}, from\n{text}'
            for kind, output in found.items() if output != expected]


def main():
    cases = [(source, use) for source in SOURCES for use in USES]
    cases += [(source, use) for source in PAIRS for use in PAIR_USES]
    with tempfile.TemporaryDirectory(prefix='parentless-') as temp, ThreadPoolExecutor(4) as pool:
        work = Path(temp)
        (work / 'package.json').write_text('{"type": "module"}')
        numbered = [(i, case, work) for i, case in enumerate(cases)]
        wrong = [line for lines in pool.map(check, numbered) for line in lines]
    assert not wrong, '\n'.join(wrong[:10]) + f'\n{len(wrong)} differ'
    print(f'parentless iterators: PASS {len(cases)} programs, interpreted and native')


if __name__ == '__main__':
    main()
