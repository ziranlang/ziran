#!/usr/bin/env python3
"""A program with a native library starts without reading the SDK's headers again, and a
changed header still rebuilds the library, even with its size and date kept."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = '''import { hostname } from "ziran/process/os";
console.log(typeof hostname());
'''


def checkout(folder):
    """This checkout through links, with its own copy of the two modules in use and its own
    parts. Service sources may not leave their module through a link."""
    root = folder / 'sdk'
    (root / 'modules').mkdir(parents=True)
    for entry in ROOT.iterdir():
        if entry.name not in ('modules', 'build'):
            (root / entry.name).symlink_to(entry)
    (root / 'build/parts').mkdir(parents=True)
    for entry in (*(ROOT / 'build').iterdir(), *(ROOT / 'build/parts').iterdir()):
        if entry.name not in ('parts', 'linux'):
            (root / entry.relative_to(ROOT)).symlink_to(entry)
    for entry in (ROOT / 'modules').iterdir():
        if entry.name in ('host', 'process'):
            shutil.copytree(entry, root / 'modules' / entry.name,
                            ignore=shutil.ignore_patterns('.git', 'build'))
        else:
            (root / 'modules' / entry.name).symlink_to(entry)
    return root


def main():
    with tempfile.TemporaryDirectory(prefix='host-header-') as temp:
        folder = Path(temp).resolve()
        root = checkout(folder)
        (folder / 'data/ziran').mkdir(parents=True)
        program = folder / 'main.ts'
        program.write_text(PROGRAM)
        env = dict(os.environ, ZIRAN_ROOT=str(root), XDG_CACHE_HOME=str(folder / 'cache'),
                   XDG_DATA_HOME=str(folder / 'data'), ZIRAN_HOT_CODE='0')
        env.pop('BUILD_DIR', None)

        def start():
            """Runs the program and gives the headers read and the libraries built."""
            log = folder / 'trace'
            text = subprocess.check_output(
                ['strace', '-f', '-e', 'trace=openat', '-o', log,
                 ROOT / 'build/ziran-compile', 'run', program],
                cwd=folder, env=env, text=True, timeout=100)
            assert text == 'string\n', text
            read = sum('/modules/host/' in line and '.h"' in line
                       for line in log.read_text().splitlines())
            # A library keeps its name, so the time tells a new one.
            return read, {(library.name, library.stat().st_ctime_ns)
                          for library in root.glob('modules/process/build/parts/*/*.so')}

        header = root / 'modules/host/interfaces.h'
        # Files from the last seconds are read each time.
        time.sleep(3)
        read, first = start()
        assert read and first, (read, first)
        read, again = start()
        assert not read and again == first, (read, first, again)
        date = header.stat()
        text = header.read_bytes()
        at = text.index(b'/*') + 3
        header.write_bytes(text[:at] + bytes([text[at] ^ 32]) + text[at + 1:])
        os.utime(header, ns=(date.st_atime_ns, date.st_mtime_ns))
        assert header.stat().st_size == date.st_size
        read, changed = start()
        assert read and changed - first, (read, first, changed)
    print('PASS a changed host header rebuilds native libraries, and an unchanged one is not read')


if __name__ == '__main__':
    main()
