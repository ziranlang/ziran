#!/usr/bin/env python3
"""Check the reader for tiny PNG previews on this computer.

Every kind of color with every filter must give the pixels that went in, rarer and larger files
must be left to Java, and damaged ones must neither crash nor read beyond their end.
Run: python3 tests/android/tiny_png.py
"""
from pathlib import Path
import random
import struct
import subprocess
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[2]
CHECK = r'''
#include "tiny_png.h"
#include <stdio.h>
#include <stdlib.h>
/* Reads files as length and bytes, and answers with width, height and pixels or 0 0. */
int main(void) {
  unsigned length;
  while (fread(&length, sizeof length, 1, stdin) == 1) {
    unsigned char *file = malloc(length ? length : 1), rgba[TINY_PNG_PIXELS * 4];
    int size[2] = {0, 0};
    if (!file || fread(file, 1, length, stdin) != length) return 1;
    if (!tiny_png(file, length, rgba, &size[0], &size[1])) size[0] = size[1] = 0;
    fwrite(size, sizeof size, 1, stdout);
    fwrite(rgba, 4, (size_t)size[0] * size[1], stdout);
    free(file);
  }
}
'''
STEPS = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}


def chunk(name, data):
    return struct.pack('>I', len(data)) + name + data + struct.pack('>I', zlib.crc32(name + data))


def filtered(row, above, step, kind):
    out = bytearray([kind])
    for i, value in enumerate(row):
        left, up = row[i - step] if i >= step else 0, above[i]
        corner = above[i - step] if i >= step else 0
        near = min((left, up, corner), key=lambda part: abs(left + up - corner - part))
        out.append((value - [0, left, up, (left + up) // 2, near][kind]) & 255)
    return bytes(out)


def png(width, height, kind, rows, depth=8, laced=0, before=b'', pieces=1, end=chunk(b'IEND', b'')):
    step, above, data = STEPS[kind], bytes(width * STEPS[kind]), b''
    for y, row in enumerate(rows):
        data += filtered(row, above, step, y % 5)
        above = row
    data = zlib.compress(data, 9)
    cut = len(data) // pieces + 1
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, depth, kind, 0, 0, laced))
            + before + b''.join(chunk(b'IDAT', data[i:i + cut]) for i in range(0, len(data), cut)) + end)


def wanted(kind, rows, colors, alpha):
    out = bytearray()
    for row in rows:
        for x in range(0, len(row), STEPS[kind]):
            part = row[x:x + STEPS[kind]]
            if kind == 3:
                rgba = [*colors[3 * part[0]:3 * part[0] + 3], alpha[part[0]] if part[0] < len(alpha) else 255]
            elif kind in (0, 4):
                rgba = [part[0]] * 3 + [part[1] if kind == 4 else 255]
            else:
                rgba = [*part[:3], part[3] if kind == 6 else 255]
            out += bytes([(value * rgba[3] + 127) // 255 for value in rgba[:3]] + [rgba[3]])
    return bytes(out)


def main():
    chance = random.Random(7)
    files, answers, good = [], [], []
    for kind, step in STEPS.items():
        for width, height in [(16, 16), (32, 32), (1, 1), (1, 40), (40, 1), (7, 11)]:
            colors, alpha = chance.randbytes(3 * 200), chance.randbytes(90)
            smooth = [chance.randrange(200) for _ in range(step)]
            rows = [bytes((smooth[i % step] + y + i // step) % 200 for i in range(width * step))
                    for y in range(height)]
            before = chunk(b'PLTE', colors) + chunk(b'tRNS', alpha) if kind == 3 else chunk(b'tEXt', b'a\0b')
            files.append(png(width, height, kind, rows, before=before, pieces=1 + width % 3))
            answers.append((width, height, wanted(kind, rows, colors, alpha)))
            good.append(files[-1])
    rows = [bytes(16 * 3) for _ in range(16)]
    for other in (png(33, 32, 0, [bytes(33)] * 32), png(16, 16, 2, rows, laced=1), png(16, 16, 2, rows, depth=16),
                  png(16, 16, 2, rows, before=chunk(b'gAMA', struct.pack('>I', 45455))),
                  png(16, 16, 2, rows, before=chunk(b'tRNS', bytes(6))), png(16, 16, 3, [bytes(16)] * 16),
                  png(16, 16, 2, rows, end=b''), png(16, 16, 2, rows[:15]), png(16, 16, 2, rows)[:-20], b'',
                  png(16, 16, 2, rows, before=chunk(b'tEXt', bytes(4096)))):
        files.append(other)
        answers.append((0, 0, b''))
    exact = len(files)
    for _ in range(20000):
        broken = bytearray(chance.choice(good))
        for _ in range(chance.randrange(1, 5)):
            broken[chance.randrange(len(broken))] = chance.randrange(256)
        files.append(bytes(broken[:chance.randrange(len(broken) + 1)] if chance.random() < .3 else broken))
    with tempfile.TemporaryDirectory(prefix='tiny-png-') as directory:
        source, program = Path(directory) / 'check.c', Path(directory) / 'check'
        source.write_text(CHECK)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all', '-Isrc/platform/android', source,
                        'src/platform/android/tiny_png.c', '-lz', '-o', program], cwd=ROOT, check=True)
        result = subprocess.run([program], input=b''.join(struct.pack('=I', len(file)) + file for file in files),
                                capture_output=True)
    assert result.returncode == 0, result.stderr.decode()[-2000:]
    out, at, read = result.stdout, 0, 0
    for number in range(len(files)):
        width, height = struct.unpack_from('=ii', out, at)
        pixels = out[at + 8:at + 8 + width * height * 4]
        at += 8 + width * height * 4
        if number < exact:
            assert (width, height, pixels) == answers[number], f'file {number} is {width} x {height}'
        read += width > 0
    assert at == len(out)
    print(f'PASS {exact} tiny PNG files, and {len(files) - exact} damaged ones, of which {read - len(good)} still show')


if __name__ == '__main__':
    main()
