#!/usr/bin/env python3
"""An image that one program checked is checked again by another one.

A new runner may refuse what an old one took. It has to say so, and must not read the
image without checks because the old one vouched for it.
"""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(runner, image):
    return subprocess.run([runner, image], capture_output=True, text=True, timeout=60)


def main():
    with tempfile.TemporaryDirectory(prefix='verified-reader-') as folder:
        work = Path(folder)
        source, image = work / 'main.ts', work / 'build/main.zx'
        image.parent.mkdir()

        def build(words):
            source.write_text(f'const words = "{words}";\nconsole.log("Hello World", words.length);\n')
            subprocess.run([ROOT / 'build/ziran-compile', 'encode', source, '--sdk-from', ROOT,
                            '-o', image], check=True, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))

        # Only images of this size and more keep what a launch found out.
        words = ' '.join(str(n * 7919 % 99991) for n in range(60000))
        build(words)
        assert image.stat().st_size >= 256 * 1024
        runner, expected = ROOT / 'build/ziran-run', f'Hello World {len(words)}\n'
        known = image.with_name(image.name + '.code')

        def checked():
            """Who checked the image: the stamp of that program's file."""
            data, at = known.read_bytes(), 128
            while data[at:at + 16].rstrip(b'\0') != b'checked':
                at += 256 + (struct.unpack_from('<Q', data, at + 240)[0] + 63 & ~63)
            return data[at + 80:at + 176].rstrip(b'\0')

        assert run(runner, image).stdout == expected
        first = checked()
        assert first, 'the file does not name its reader'
        assert run(runner, image).stdout == expected and checked() == first
        other = work / 'other-runner'
        shutil.copy2(runner, other)
        assert run(other, image).stdout == expected
        assert checked() != first, 'another program trusted the first one'

        # A damaged image never crashes its reader.
        build('few')
        data = bytearray(image.read_bytes())
        for at in range(12, len(data)):
            image.write_bytes(data[:at] + bytes([data[at] ^ 0xff]) + data[at + 1:])
            done = run(runner, image)
            assert done.returncode >= 0, f'byte {at}: signal {-done.returncode}'
    print('PASS what one program found out about an image does not hold for another one')


if __name__ == '__main__':
    sys.exit(main())
