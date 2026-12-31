#!/usr/bin/env python3
"""A program that keeps computing gets compiled functions while it runs, in small
libraries that become one, and starts with them the next time. A library that does not
fit is replaced. Programs that end sooner get one after several launches. The output and
the exit status stay the same."""
import hashlib
import os
from pathlib import Path
import re
import struct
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


# Calls through the wrappers of public functions, with and without a receiver, with
# missing, extra and collected arguments, and errors that name their functions.
SHORT = '''
class Shape {
  constructor(name, ...sides) { this.name = name; this.sides = sides; }
  total(scale = 1, ...more) { return this.sides.concat(more).reduce((a, b) => a + b * scale, 0); }
}
function pair(a, b) { return [a, b, arguments.length]; }
function rest(first, ...others) { return first + ":" + others.join(); }
function fail(depth) { if (!depth) throw new TypeError("deep"); return fail(depth - 1); }
globalThis.calls = [pair, rest];
const seen = [];
for (let i = 0; i < 3000; i++) {
  const shape = new Shape("s" + i % 7, i, i + 1);
  if (i % 500 == 0) seen.push(shape.total(), shape.total(2, 5, 6), calls[0](i), calls[0](i, 2, 3), calls[1](i, 4, 5));
}
try { fail(5); } catch (e) { seen.push(e.name, e.message, e.stack.split("\\n").filter((l) => l.includes("fail")).length); }
console.log(JSON.stringify(seen));
let deep = 0;
(function down() { deep++; try { down(); } catch {} })();
console.log(deep > 100);
throw new RangeError("last");
'''


def short_launches(compiler, temp, env):
    """Launches too short for a look add up. The one that completes the time leaves the
    compiler running, and later ones start with every function that was used."""
    source, image = temp / 'short.js', temp / 'short.zx'
    source.write_text(SHORT)
    subprocess.run([compiler, 'build', source, '--target', 'zx01', '-o', image],
                   check=True, env=env, stdout=subprocess.DEVNULL)
    cache = temp / 'short'
    native = cache / 'ziran/native'

    def run(after):
        result = subprocess.run([compiler, 'run', image], text=True, timeout=60, capture_output=True,
                                env=dict(env, XDG_CACHE_HOME=str(cache), ZIRAN_HOT_CODE=after))
        return result.returncode, result.stdout, result.stderr

    run('0')  # The first launch of a new build may print warnings of host libraries.
    expected = run('0')
    assert expected[0] == 1 and 'RangeError: last' in expected[2], expected
    assert not list(native.glob('aot-*')), 'ZIRAN_HOT_CODE=0 must leave nothing'
    assert run('1000') == expected
    seen = list(native.glob('aot-*'))
    assert len(seen) == 1 and seen[0].name.endswith('.so.seen'), seen
    library = seen[0].with_suffix('')
    first = seen[0].read_bytes()
    seen[0].write_bytes(b'damaged')
    assert run('1000') == expected
    second = seen[0].read_bytes()
    assert len(second) == len(first), 'a damaged record starts anew'
    seconds = struct.unpack_from('d', second, 8)[0]
    assert seconds > 0
    assert run(str(seconds * 1.2)) == expected
    for _ in range(240):
        if library.exists():
            break
        time.sleep(0.5)
    assert library.exists(), 'the last launch must leave a library'
    assert struct.unpack_from('d', seen[0].read_bytes(), 8)[0] < 0, 'and not start another'
    assert run('1000') == expected
    assert run('1000') == expected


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
            """The finished libraries. A program may end before its compiler does."""
            native = cache / 'ziran/native'
            for _ in range(240):
                names = [path.name for path in native.glob('aot-*') if path.suffix != '.seen']
                if not any(name.endswith(('.zx', '.profile')) for name in names):
                    break
                time.sleep(0.5)
            assert all(re.fullmatch(r'aot-\w+\.so(\.\d+)?', name) for name in names), names
            return [native / name for name in names]

        expected, plain = run('0')
        assert not libraries(), 'ZIRAN_HOT_CODE=0 must not compile'
        assert run('0.2')[0] == expected
        assert libraries()
        # What the first run left in several libraries is joined.
        assert run('0.2')[0] == expected
        assert run('0.2')[0] == expected
        made = libraries()
        assert len(made) == 1 and made[0].suffix == '.so', made
        output, compiled = run('100')
        assert output == expected
        digest = hashlib.sha256(image.read_bytes()).hexdigest().encode()
        library = made[0].read_bytes()
        assert digest in library
        for broken in (b'', b'no library', library.replace(digest, digest[::-1])):
            made[0].write_bytes(broken)
            assert run('100')[0] == expected
            assert not libraries(), 'a library that does not fit must go'
        assert run('0.2')[0] == expected
        assert libraries()
        short_launches(compiler, temp, env)
        print(f'PASS compiled while running; {plain:.1f} s interpreted, {compiled:.1f} s compiled')


main()
