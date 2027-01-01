#!/usr/bin/env python3
"""A launch reuses the machine code of an earlier one: the output, errors and source lines
stay the same, and damaged code is not run."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import platform
import shutil
import struct
import subprocess
import sys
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
/* The initializer of the module fills these. */
static const char *const names[] = {"zero", "one", "two", "three", "two", ""};
static struct { const char *name; int (*call)(int); double weight; long long wide; } table[] = {
    {"depth", depth, 0.5, -5000000000LL}, {"\xc3\xa9t\xc3\xa9", depth, 2.25, 7}, {names[0], 0, -0.0, 1}};
static const unsigned char blob[] = {0, 255, 128, 7, 0, 0, 9};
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
  printf("%s %s %d %d %s %.2f %lld %d %d\n", names[3], table[1].name, table[0].call(9),
         table[2].call == 0, table[2].name, table[1].weight, table[0].wide, blob[1] + blob[6],
         names[2] == names[4]);
  if (argc > 2) printf("%d\n", divide(argc, atoi(argv[2])));
  return 3;
}
'''


# Everything here belongs to the module's initializer, which runs once.
SCRIPT = '''const words: string[] = [];
let total = 0;
for (let i = 0; i < 500; i++) {
  total = (total * 31 + i) | 0;
  if (i % 100 === 0) words.push(`w${i}`);
}
const twice = (n: number): number => n * 2;
const offset = total & 7;
const shifted = (n: number): number => n + offset;
class Point { constructor(public x: number, public y: number) {} sum(): number { return this.x + this.y; } }
console.log(words.join("-"), total, twice(21), shifted(1), new Point(1, 2.5).sum(), typeof twice);
const parsed: unknown = JSON.parse(total === 12345 ? "1" : '{"a": [1, "\u00e9"]}');
console.log(JSON.stringify(parsed));
const late: number[] = JSON.parse("[1, 2]") as number[];
console.log(late.map(twice).join());
(null as unknown as Point).sum();
'''


# A small image keeps only its machine code: after the head of the file and of the part.
HEAD, CODE = 128, 128 + 256


def code_of(image):
    return image.with_name(image.name + '.code')


def script(folder, base):
    """A program whose work is all in its initializer, ending in an error."""
    source, image = folder / 'top.ts', folder / 'build/top.zx'
    source.write_text(SCRIPT)
    subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '--target', 'zx', '-o', image],
                   env=base, check=True, timeout=60)

    def run(keep):
        done = subprocess.run([ROOT / 'build/ziran-run', image], env=dict(base, ZIRAN_KEEP_CODE=keep),
                              capture_output=True, timeout=60)
        return done.returncode, done.stdout, done.stderr

    plain = run('0')
    assert plain[0] and plain[1].count(b'\n') == 3 and b'top:16: in <init>' in plain[2], plain
    for _ in range(3):
        assert run('1') == plain, (run('1'), plain)

    # A closure captures a different value on each call. Its checked instructions
    # may be shared across launches, but the captured values must stay live.
    source.write_text("""function add(n: number) {
  return (i: number) => n + i;
}
const one = add(1), two = add(2);
console.log(one(10), two(10), one(20));
""")
    subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '--target', 'zx', '-o', image],
                   env=base, check=True, timeout=60)
    plain = run('0')
    assert plain == (0, b'11 12 21\n', b''), plain
    assert run('1') == plain and run('1') == plain
    path = code_of(image)
    data = bytearray(path.read_bytes())
    assert data[CODE:CODE + 8] == b'ZXCODE3\0'
    count, = struct.unpack_from('<I', data, CODE + 8)
    offsets = struct.unpack_from(f'<{count}I', data, CODE + 40)
    bodies = [CODE + at * 8 for at in offsets if at > 1 and
              struct.unpack_from('<I', data, CODE + at * 8 + 16)[0] == 0]
    assert bodies, 'no decoded closure saved'
    for offset in bodies:
        data[offset + 64] ^= 0x40
    path.write_bytes(data)
    assert run('1') == plain, 'damaged decoded instructions affected the output'


def main():
    if platform.machine() != 'x86_64' or not platform.system() == 'Linux':
        print('SKIP kept machine code needs Linux on x86-64')
        return
    with tempfile.TemporaryDirectory(prefix='kept-code-') as temp:
        folder = Path(temp)
        (folder / 'build').mkdir()
        source, image, loose = folder / 'main.c', folder / 'build/main.zx', folder / 'main.zx'
        source.write_text(PROGRAM)
        base = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(folder / 'cache'),
                    XDG_DATA_HOME=str(folder / 'data'), ZIRAN_HOT_CODE='0')
        subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '--target', 'zx',
                        '-o', image], env=base, check=True, timeout=60)
        script(folder, base)
        path = code_of(image)

        def run(*arguments, keep='1', image=image):
            done = subprocess.run([ROOT / 'build/ziran-run', image, *arguments],
                                  env=dict(base, ZIRAN_KEEP_CODE=keep), capture_output=True,
                                  timeout=60)
            return done.returncode, done.stdout, done.stderr

        def files():
            return {p: (p.stat().st_ino, p.stat().st_size) for p in image.parent.glob('main.zx.code*')}

        plain, failed, good = run(keep='0'), run('0', keep='0'), run('2', keep='0')
        assert plain[0] == 3 and plain[1].count(b'\n') == 2 and not plain[2], plain
        assert failed[0] and b'main.c:' in failed[2], failed
        assert not files(), files()
        shutil.copyfile(image, loose)
        assert run(image=loose) == plain and not code_of(loose).exists(), 'no place for it'
        assert run() == plain and set(files()) == {path}, files()
        assert run('2') == good and run('2') == good
        # The failing call runs kept code and names the same source line.
        assert run('0') == failed, (run('0'), failed)
        settled = files()
        assert run() == plain and run('2') == good
        assert files() == settled, 'a run that needed nothing new wrote the code again'
        whole = path.read_bytes()
        with (ROOT / 'build/ziran-run').open('rb') as stream:
            runner = hashlib.file_digest(stream, 'sha256').hexdigest().encode()
        digest = hashlib.sha256(image.read_bytes()).hexdigest().encode()
        assert whole[:8] == b'ZXKEPT1\0' and whole[8:72] == digest
        assert whole[HEAD:HEAD + 80] == b'code'.ljust(16, b'\0') + runner

        # A launch that was killed while it wrote leaves half a file to the next one.
        path.unlink()
        path.with_name(path.name + '.new').write_bytes(b'partial')
        assert run() == plain and set(files()) == {path} and path.stat().st_size > HEAD
        path.unlink()
        with ThreadPoolExecutor(4) as pool:
            launches = [pool.submit(run) for _ in range(4)]
            assert all(job.result() == plain for job in launches)
        published = files()
        assert set(published) == {path} and run() == plain and files() == published
        # The run must notice each damage and go on without the file.
        step = max(1, len(whole) // 97)
        for at in range(0, len(whole), step):
            path.write_bytes(whole[:at] + bytes([whole[at] ^ 0x5a]) + whole[at + 1:])
            assert run('2') == good, f'byte {at} of {len(whole)}'
        for size in (0, 100, HEAD, 200, len(whole) // 2, len(whole) - 8):
            path.write_bytes(whole[:size])
            assert run('2') == good, f'only {size} of {len(whole)} bytes'
        path.write_bytes(whole)
        path.chmod(0o666)
        assert run('2') == good and path.stat().st_mode & 0o777 == 0o600, 'others could write it'
        # A new version of the program takes the file over.
        image.write_bytes((folder / 'build/top.zx').read_bytes())
        assert run() == (0, b'11 12 21\n', b'') and set(files()) == {path}
        assert path.read_bytes()[8:72] == hashlib.sha256(image.read_bytes()).hexdigest().encode()
        assert path.stat().st_size == code_of(folder / 'build/top.zx').stat().st_size
        left = [str(p) for name in ('cache', 'data') for p in (folder / name).glob('ziran/[!.]*')]
        assert not left, left
    print('PASS kept machine code gives the same results, and damaged code is not run')


if __name__ == '__main__':
    main()
