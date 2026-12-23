#!/usr/bin/env python3
"""An image that one program checked is checked again by another one.

A new runner may refuse what an old one took. It has to say so, and must not read the
image without checks because the old one vouched for it.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(runner, image, apps):
    return subprocess.run([runner, image], capture_output=True, text=True, timeout=60,
                          env=dict(os.environ, ZIRAN_APPS_ROOT=str(apps)))


def main():
    with tempfile.TemporaryDirectory(prefix='verified-reader-') as folder:
        work = Path(folder)
        source, image, apps = work / 'main.ts', work / 'main.zx', work / 'apps'
        source.write_text('console.log("Hello World");\n')
        subprocess.run([ROOT / 'build/ziran-compile', 'encode', source, '--sdk-from', ROOT,
                        '-o', image], check=True, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
        runner = ROOT / 'build/ziran-run'
        assert run(runner, image, apps).stdout == 'Hello World\n'
        marker, = (apps / 'verified').iterdir()
        first = marker.read_text()
        assert first.strip(), 'the marker does not name its reader'
        assert run(runner, image, apps).stdout == 'Hello World\n'
        assert marker.read_text() == first
        other = work / 'other-runner'
        shutil.copy2(runner, other)
        assert run(other, image, apps).stdout == 'Hello World\n'
        assert marker.read_text() != first, 'another program trusted the marker'

        # A damaged image that something vouched for with an empty marker of old times.
        data = bytearray(image.read_bytes())
        for at in range(12, len(data)):
            broken = work / 'broken.zx'
            broken.write_bytes(data[:at] + bytes([data[at] ^ 0xff]) + data[at + 1:])
            digest = subprocess.run(['sha256sum', broken], capture_output=True, text=True,
                                    check=True).stdout.split()[0]
            (apps / 'verified' / digest).touch()
            done = run(runner, broken, apps)
            assert done.returncode >= 0, f'byte {at}: signal {-done.returncode}'
    print('PASS markers of checked images hold for one program')


if __name__ == '__main__':
    sys.exit(main())
