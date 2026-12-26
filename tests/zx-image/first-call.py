#!/usr/bin/env python3
"""Damaged images against a full check and against checks at each first call."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = '''const names = ["a", "b"];
function twice(n: number): number { return n * 2; }
function counter(start: number): () => number { let n = start; return () => { n += 1; return n; }; }
export function probe(): number {
  const next = counter(40);
  let total = twice(names.length) - 4;
  for (const name of names) total += name.length;
  next(); next();
  return next() + total - 2;
}
export async function later(n: number): Promise<string> {
  try { await null; return names[n] + `:${n}`; } catch (error) { return String(error); }
}
'''


def run(*args, env=None):
    result = subprocess.run([str(a) for a in args], cwd=ROOT, env=env,
                            capture_output=True, text=True, timeout=1200)
    if result.returncode:
        raise RuntimeError(f'{args}: {result.stdout[-2000:]}{result.stderr[-4000:]}')
    return result.stdout.strip()


def check_ranges(checker, image, env):
    # Discard refused-image scratch at each process boundary. The time limit
    # applies to a fixed amount of work even as linked library code grows.
    size = image.stat().st_size
    batch = 512
    jobs = max(1, min(8, int(os.environ.get('ZX_FIRST_CALL_JOBS', '2'))))

    def check(begin):
        end = min(begin + batch, size)
        text = run(checker, 'damage', image, begin, end, env=env)
        counts = tuple(map(int, re.findall(r'\d+', text)))
        if len(counts) != 4 or counts[0] != (end - begin) * 4 or sum(counts[1:]) != counts[0]:
            raise RuntimeError(f'incomplete first-call range {begin}..{end}: {text}')
        return counts

    totals = [0] * 4
    print(f'{size} image bytes, {jobs} workers, {batch} bytes per range', flush=True)
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        for index, counts in enumerate(pool.map(check, range(0, size, batch)), 1):
            totals = [a + b for a, b in zip(totals, counts)]
            if index % 16 == 0:
                print(f'{totals[0]} of {4 * size} checks complete', flush=True)
    if totals[0] != size * 4 or not totals[2]:
        raise RuntimeError(f'incomplete first-call coverage: {totals}')
    print('%d damaged images: %d refused while loading, %d at a first call, %d accepted by both'
          % tuple(totals), flush=True)


def main():
    portable = (ROOT / 'zx-runtime/portable.mk').read_text()
    sources = re.findall(r'src/\S+\.c', portable)
    with tempfile.TemporaryDirectory(prefix='zx-first-call-') as directory:
        work = Path(directory)
        source, image = work / 'program.ts', work / 'program.zx'
        source.write_text(PROGRAM)
        run('build/ziran-compile', 'build', source, '-o', image)
        checkers = {}
        for name in ('address,undefined', 'thread'):
            checkers[name] = work / name.split(',')[0]
            run(os.environ.get('CLANG', 'clang'), '-std=gnu11', '-g', '-O1', '-pthread',
                '-DZX_PORTABLE', '-fsanitize=' + name, '-fno-sanitize-recover=all',
                '-fno-omit-frame-pointer', '-Isrc', 'tests/zx-image/first-call.c', *sources,
                'src/zx/context.c', '-lm', '-o', checkers[name])
        # A refused image may leave decode scratch behind; the process then ends.
        env = dict(os.environ, ASAN_OPTIONS='detect_leaks=0', TSAN_OPTIONS='halt_on_error=1')
        check_ranges(checkers['address,undefined'], image, env)
        print(run(checkers['thread'], 'threads', image, env=env))
        data = bytearray(image.read_bytes())
        # The first instruction word before the constant 40 is on a cold path.
        at = data.index(struct.pack('<d', 40.0)) - 4
        data[at] = 255
        broken = work / 'broken.zx'
        broken.write_bytes(data)
        print(run(checkers['thread'], 'refused', broken, env=env))
    print('PASS first calls refuse what a full check refuses')


if __name__ == '__main__':
    main()
