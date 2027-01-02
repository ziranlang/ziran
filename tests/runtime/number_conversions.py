#!/usr/bin/env python3
"""Conversions between Numbers, words and binary32 values. Machine code, the same steps in a loop and a
compiled program give the results that Node gives, also far outside the range of an integer."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = r'''
const edges: number[] = [0, -0, 0.5, -0.5, 1.9, -1.9, NaN, Infinity, -Infinity, 2147483647, 2147483648.5, -2147483648.5,
  -2147483649, 4294967295.9, 4294967296, 1e-320, 1.17549435e-38, 3.4028235677973366e38, 1e39, 16777217, 0.1, -0.1,
  9007199254740993, 2 ** 62, 2 ** 63, -(2 ** 63), 2 ** 63 + 2048, -(2 ** 63) - 2048, 2 ** 64 + 4096 * 3, 1.5 * 2 ** 79,
  -(2 ** 83) - 2 ** 31, 2 ** 84 + 2 ** 32, 2 ** 95, -(2 ** 95), -(2 ** 95) - 2 ** 43, 2 ** 100, -1.7e308];
/* Each has a loop that only computes, so that its steps have registers of their own. */
function words(x: number, n: number): number {
  let sum = 0;
  for (let i = 0; i < n; i = (i + 1) | 0) sum = (sum + (x | 0) + ((x + i) >>> 0)) | 0;
  return sum;
}
function singles(x: number, n: number): number {
  let sum = 0;
  for (let i = 0; i < n; i = (i + 1) | 0) sum = Math.fround(Math.fround(x) + Math.fround(sum * 0.5 + i));
  return sum;
}
function choices(x: number, n: number): number {
  let sum = 0;
  for (let i = 0; i < n; i = (i + 1) | 0) { if (sum > 1e9) sum = 0; sum = sum + Math.imul(x, i) * 0.25; }
  return sum;
}
let out = "";
for (const n of [1, 3, 200]) for (const x of edges) out += [words(x, n), singles(x, n), choices(x, n)].join(" ") + "\n";
console.log(out);
'''
NATIVE = r'''#include <stdint.h>
#include <stdio.h>
static double convert(double x, int n) {
  double sum = 0;
  for (int i = 0; i < n; i++) {
    int word = (int)(x + i);
    unsigned positive = (unsigned)(x + 2147483649.0);
    int64_t wide = (int64_t)x * 3;
    sum += word * 0.5 + positive + (float)word * 0.1f + (float)(word * 3u) + (double)wide + (float)wide;
  }
  return sum;
}
int main(void) {
  static const double values[] = {0.5, -0.5, 1.9, -7.9, 1e9, -2147483648.5, 2147483000.25, 16777217, -16777219};
  for (int n = 1; n < 400; n += 199) {
    for (unsigned i = 0; i < sizeof values / sizeof *values; i++) printf("%.9f\n", convert(values[i], n));
  }
  return 0;
}
'''
OUTSIDE = r'''static int sum = 0;
int main(void) {
  for (int i = 0; i < 400; i++) sum += (int)(2147483300.0 + i);
  return 0;
}
'''


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    with tempfile.TemporaryDirectory(prefix='zx-conversions-') as folder:
        work = Path(folder)
        (work / 'script.ts').write_text(SCRIPT)
        (work / 'native.c').write_text(NATIVE)
        (work / 'outside.c').write_text(OUTSIDE)
        subprocess.run(['cc', '-std=c99', '-O1', '-fwrapv', '-ffp-contract=off', work / 'native.c', '-o', work / 'native'],
                       check=True, timeout=60)
        expected = {'script.ts': subprocess.run(['node', work / 'script.ts'], capture_output=True, text=True, check=True,
                                                timeout=60).stdout,
                    'native.c': subprocess.run([work / 'native'], capture_output=True, text=True, check=True,
                                               timeout=60).stdout}
        reader = work / 'reader'
        subprocess.run(['cc', '-std=c99', '-O2', '-D_DEFAULT_SOURCE', '-I', ROOT / 'src', ROOT / 'zx-runtime/tests/reader.c',
                        ROOT / 'src/zx/context.c', ROOT / 'build/libzx.a', '-lm', '-lpthread', '-o', reader],
                       check=True, timeout=120)
        for name, right in expected.items():
            image, package = work / (name + '.zx'), work / (name + '.package')
            subprocess.run([ROOT / 'build/ziran-compile', 'build', work / name, '--target', 'zx', '-o', image], check=True,
                           env=env, stdout=subprocess.DEVNULL, timeout=120)
            subprocess.run([ROOT / 'build/ziran-compile', 'package', image, '-o', package], check=True, env=env,
                           capture_output=True, timeout=120)
            ways = {'machine code': [ROOT / 'build/ziran-run', image], 'a loop of steps': [reader, image, '--run'],
                    'compiled code': [package / 'ziran-run', '--config', package / 'launch.json']}
            for way, command in ways.items():
                result = subprocess.run(command, env=env, capture_output=True, text=True, timeout=60)
                if result.returncode or result.stdout != right:
                    lines = zip(right.splitlines(), result.stdout.splitlines())
                    wrong = [(i, a, b) for i, (a, b) in enumerate(lines) if a != b][:5]
                    raise SystemExit(f'{name} in {way}: {result.stderr} {wrong}')
                print('PASS', name, 'in', way)
        subprocess.run([ROOT / 'build/ziran-compile', 'build', work / 'outside.c', '--target', 'zx', '-o', work / 'outside.zx'],
                       check=True, env=env, stdout=subprocess.DEVNULL, timeout=120)
        result = subprocess.run([ROOT / 'build/ziran-run', work / 'outside.zx'], env=env, capture_output=True, text=True,
                                timeout=60)
        assert result.returncode and 'out of range integer conversion' in result.stderr, result
        print('PASS machine code reports a number outside int')


if __name__ == '__main__':
    main()
