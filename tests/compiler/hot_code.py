#!/usr/bin/env python3
"""A program that keeps computing gets compiled functions while it runs, and starts
with them the next time. The output stays the same."""
import os
from pathlib import Path
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
SOURCE = '''
class Bag { items: number[] = []; add(x: number) { this.items.push(x); } }
function mix(x: number, y: number): number { return (x * 31 + y) % 1000003; }
function name(n: number): string { return n % 7 == 0 ? "seven" : "k" + (n % 5); }
function early(n: number): number { let s = 0; for (let i = 0; i < n; i++) s = mix(s, i); return s; }
function late(n: number): number {
  const seen: Record<string, number> = {};
  const bag = new Bag();
  for (let i = 0; i < n; i++) {
    const key = name(i);
    seen[key] = (seen[key] ?? 0) + mix(i, 3);
    if (i % 1000 == 0) bag.add(seen[key]);
    try { if (i % 5000 == 0) throw new Error(key); } catch (e) { seen.errors = (seen.errors ?? 0) + 1; }
  }
  return Object.values(seen).reduce((a, b) => mix(a, b), bag.items.length);
}
let total = 0;
for (let round = 0; round < ROUNDS; round++) total = mix(total, early(20000));
for (let round = 0; round < ROUNDS; round++) total = mix(total, late(20000));
console.log(total);
'''


def main():
    with tempfile.TemporaryDirectory(prefix='hot-code-') as temp:
        temp = Path(temp)
        cache = temp / 'cache'
        source = temp / 'main.ts'
        source.write_text(SOURCE.replace('ROUNDS', '500'))
        image = temp / 'main.zx'
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        compiler = str(ROOT / 'build/ziran-compile')
        subprocess.run([compiler, 'build', source, '--target', 'zx01', '-o', image],
                       check=True, env=env, stdout=subprocess.DEVNULL)
        env['XDG_CACHE_HOME'] = str(cache)

        def run(after):
            start = time.monotonic()
            output = subprocess.run([compiler, 'run', image], check=True, text=True, timeout=300,
                                    capture_output=True, env=dict(env, ZIRAN_HOT_CODE=after)).stdout
            return output, time.monotonic() - start

        def libraries():
            return list((cache / 'ziran/native').glob('aot-*.so'))

        expected, plain = run('0')
        assert not libraries(), 'ZIRAN_HOT_CODE=0 must not compile'
        assert run('1')[0] == expected
        # A program may end before its compiler does.
        for _ in range(240):
            if libraries() and not list((cache / 'ziran/native').glob('*.profile')):
                break
            time.sleep(0.5)
        assert len(libraries()) == 1, libraries()
        output, compiled = run('100')
        assert output == expected
        print(f'PASS compiled while running; {plain:.1f} s interpreted, {compiled:.1f} s compiled')


main()
