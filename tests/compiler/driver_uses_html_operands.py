#!/usr/bin/env python3
"""The driver's HTML scan must not read operands that short instructions lack."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache')) / 'ziran/tests'
    cache.mkdir(parents=True, exist_ok=True)
    wrapper = cache / 'asan-driver-cc'
    if not wrapper.exists():
        wrapper.write_text(f'#!/bin/sh\nexec {os.environ.get("CC", "cc")} '
                           '-fsanitize=address,undefined -g "$@"\n')
        wrapper.chmod(0o755)
    with tempfile.TemporaryDirectory(prefix='driver-uses-html-', dir=cache) as directory:
        work = Path(directory)
        build = work / 'build'
        environment = dict(os.environ, ZIRAN_ROOT=str(ROOT),
                           XDG_CACHE_HOME=str(cache / 'asan-driver-compile'),
                           ASAN_OPTIONS='detect_leaks=0')
        subprocess.run(['make', '-s', f'BUILD_DIR={build}', f'CC={wrapper}',
                        f'{build}/ziran-compile'], cwd=ROOT, env=environment,
                       check=True, timeout=1800)
        assert b'__asan_init' in (build / 'ziran-compile').read_bytes(), \
            'the driver must be built with AddressSanitizer'
        source = work / 'main.ts'
        source.write_text('const word: string = "ready"\nconsole.log(word)\n')
        result = subprocess.run(
            [build / 'ziran-compile', 'build', source, '--target', 'native',
             '-o', work / 'program'], cwd=ROOT, env=environment,
            capture_output=True, text=True, timeout=600)
        assert result.returncode == 0, result.stderr
        subprocess.run([work / 'program'], cwd=ROOT, env=environment,
                       check=True, timeout=60)
    print('PASS driver_uses_html scans instructions without reading missing operands')


if __name__ == '__main__':
    main()
