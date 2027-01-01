#!/usr/bin/env python3
"""Functions pass function pointers and ZX values to each other. Machine code, the same steps in a loop
and the plain interpreter give the same results, also where a call needs a new part of the stack."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = r'''#include <stdint.h>
#include <zx.h>
#define EXPECTED UINT64_C(3026048941330843)
typedef double (*Step)(double);
static double half(double x) { return x / 2; }
static double next(double x) { return x + 1; }
static uint64_t total = 7;
static void add(double x) { total = (total ^ (uint64_t)(int64_t)(x * 8)) * UINT64_C(1099511628211); }
/* Values of both forms between each other, and more than eight of them. */
static double apply(int n, Step f, int64_t wide, zx_value data, double x, Step g) {
  double y = n & 1 ? f(x) : g(x);
  return y + (double)wide + zxv_as_number(data);
}
static double many(int a, zx_value b, int c, Step d, double e, zx_value f, int g, zx_value h, float i, Step j, int k) {
  return a + zxv_as_number(b) * 2 + c * 3 + d(e) + zxv_length(f) + g * 5 + zxv_as_number(h) * 7 + i + j(k);
}
static zx_value other(int n, zx_value x, zx_value y) { return n & 1 ? x : y; }
static zx_value pass(int n, zx_value x, zx_value y) { return other(n + 1, y, other(n, x, y)); }
/* Every level keeps a value of its own. The frames fill several parts of the stack. */
static double deep(int n, zx_value kept, Step f) {
  zx_value mine = zxv_number(n);
  double below = n ? deep(n - 1, mine, n & 1 ? half : next) : 0;
  return f(below) + zxv_as_number(kept) - zxv_as_number(mine);
}
static int same(Step f, Step g) { return f == g; }
static void zx_module_init(void) {
  zx_value list = zx_list(1, 2, 3);
  for (int i = 0; i < 3000; i++) {
    add(apply(i, half, i * 5000000000LL, zxv_number(i * 0.5), i, next));
    add(many(i, zxv_number(i), i & 7, half, i * 0.25, list, 3, zxv_number(2), 1.5f, next, i));
    add(zxv_as_number(pass(i, zxv_number(i), zxv_number(-i))));
    add(same(i & 2 ? half : next, half) * 2 + same(0, i & 1 ? half : 0));
    if (i % 100 == 0) add(deep(i / 10, zxv_number(i), half));
  }
  if (total >> 12 != EXPECTED) {
    zxv_throw(zxv_error(zxv_to_string(zxv_number((double)(total >> 12)))));
  }
}
'''


def main():
    with tempfile.TemporaryDirectory(prefix='zx-passed-') as work:
        source, image, reader = (Path(work) / name for name in ('passed.c', 'passed.zx', 'reader'))
        source.write_text(PROGRAM)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '--target', 'zx', '-o', image], check=True,
                       env=env, stdout=subprocess.DEVNULL, timeout=120)
        # The portable library has no machine code. It runs the steps in a loop.
        subprocess.run(['cc', '-std=c99', '-O2', '-D_DEFAULT_SOURCE', '-I', ROOT / 'src', ROOT / 'zx-runtime/tests/reader.c',
                        ROOT / 'src/zx/context.c', ROOT / 'build/libzx.a', '-lm', '-lpthread', '-o', reader],
                       check=True, timeout=120)
        # A compiled program takes neither way.
        package = Path(work) / 'package'
        subprocess.run([ROOT / 'build/ziran-compile', 'package', image, '-o', package], check=True, env=env,
                       capture_output=True, timeout=120)
        ways = {'machine code': [ROOT / 'build/ziran-run', image], 'a loop of steps': [reader, image, '--run'],
                'compiled code': [package / 'ziran-run', '--config', package / 'launch.json']}
        for way, command in ways.items():
            result = subprocess.run(command, env=env, capture_output=True, text=True, timeout=60)
            if result.returncode:
                raise SystemExit(f'{way}: {result.stderr}')
            print('PASS values and function pointers pass between functions in', way)


if __name__ == '__main__':
    main()
