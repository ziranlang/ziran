#!/usr/bin/env python3
"""A launch reuses the machine code of an earlier one: the output, errors and source lines
stay the same, and damaged code is not run."""
import os
from pathlib import Path
import platform
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = r'''#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef struct { int64_t wide; double real; float half; unsigned char byte; } Row;
static Row rows[64];
static uint64_t mix(uint64_t x) { return (x ^ x >> 29) * UINT64_C(0xbf58476d1ce4e5b9); }
static double scale(double x, float y) { return x * 1.5 + y; }
static int depth(int n) { return n < 2 ? n : depth(n - 1) + depth(n - 2); }
static int order(const void *a, const void *b) {
  int64_t x = ((const Row *)a)->wide, y = ((const Row *)b)->wide;
  return (x > y) - (x < y);
}
static int (*volatile picked)(int) = depth;
static unsigned long sum(const char *text) {
  unsigned long total = 5381;
  while (*text) total = total * 33 + (unsigned char)*text++;
  return total;
}
static int divide(int a, int b) {
  return a / b;
}
int main(int argc, char **argv) {
  uint64_t seed = 7;
  double total = 0;
  for (int i = 0; i < 64; i++) {
    seed = mix(seed + i);
    rows[i] = (Row){(int64_t)seed >> 8, (double)(seed % 1000), i / 3.0f, (unsigned char)seed};
    total = scale(total, rows[i].half) / 3;
  }
  qsort(rows, 64, sizeof *rows, order);
  printf("%lld %d %.6f %d %lu\n", (long long)rows[5].wide, rows[9].byte, total, picked(15),
         sum("machine code"));
  if (argc > 2) printf("%d\n", divide(argc, atoi(argv[2])));
  return 3;
}
'''


def main():
    if platform.machine() != 'x86_64' or not platform.system() == 'Linux':
        print('SKIP kept machine code needs Linux on x86-64')
        return
    with tempfile.TemporaryDirectory(prefix='kept-code-') as temp:
        folder = Path(temp)
        source, image = folder / 'main.c', folder / 'main.zx'
        source.write_text(PROGRAM)
        base = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(folder / 'cache'),
                    XDG_DATA_HOME=str(folder / 'data'), ZIRAN_HOT_CODE='0')
        subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '--target', 'zx',
                        '-o', image], env=base, check=True, timeout=60)
        store = folder / 'cache/ziran/native'

        def run(*arguments, keep='1'):
            done = subprocess.run([ROOT / 'build/ziran-run', image, *arguments],
                                  env=dict(base, ZIRAN_KEEP_CODE=keep), capture_output=True,
                                  timeout=60)
            return done.returncode, done.stdout, done.stderr

        def files():
            return {p: (p.stat().st_ino, p.stat().st_size) for p in store.glob('*')}

        plain, failed, good = run(keep='0'), run('0', keep='0'), run('2', keep='0')
        assert plain[0] == 3 and plain[1].count(b'\n') == 1 and not plain[2], plain
        assert failed[0] and b'main.c:' in failed[2], failed
        assert not files(), files()
        assert run() == plain
        first = files()
        assert len(first) == 1 and next(iter(first)).suffix == '.code', first
        assert run('2') == good and run('2') == good
        # The failing call runs kept code and names the same source line.
        assert run('0') == failed, (run('0'), failed)
        settled = files()
        assert run() == plain and run('2') == good
        assert files() == settled, 'a run that needed nothing new wrote the code again'
        path, = settled
        whole = path.read_bytes()
        # Each damaged file still has its name. The run must notice and go on without it.
        step = max(1, len(whole) // 97)
        for at in range(0, len(whole), step):
            path.write_bytes(whole[:at] + bytes([whole[at] ^ 0x5a]) + whole[at + 1:])
            assert run('2') == good, f'byte {at} of {len(whole)}'
        for size in (0, 100, 192, 200, len(whole) // 2, len(whole) - 8):
            path.write_bytes(whole[:size])
            assert run('2') == good, f'only {size} of {len(whole)} bytes'
        path.write_bytes(whole)
        assert run('2') == good
        assert not [p for p in store.iterdir() if p.name.startswith('.')]
    print('PASS kept machine code gives the same results, and damaged code is not run')


if __name__ == '__main__':
    main()
