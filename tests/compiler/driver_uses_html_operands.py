#!/usr/bin/env python3
"""The compiler must stay inside its memory for programs that once led it outside."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = {
    # The driver looks for HTML in instructions with fewer operands than it reads.
    'main.ts': """const word: string = "ready"
console.log(word)
""",
    # A loop with a store in a function with as many registers as the number of the
    # kind of memory that the store names.
    'main.c': """#include <stdio.h>

static void *place[3];

static void fill(void **at, int count) {
  for (int i = 0; i < count; i++) {
    *at = at;
  }
}

int main(void) {
  fill(place + 1, 3);
  puts(place[1] == place + 1 && !place[2] ? "ready" : "wrong");
  return 0;
}
""",
}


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
        for name, text in PROGRAMS.items():
            source = work / name
            source.write_text(text)
            result = subprocess.run(
                [build / 'ziran-compile', 'build', source, '--target', 'native',
                 '-o', work / 'program'], cwd=ROOT, env=environment,
                capture_output=True, text=True, timeout=600)
            assert result.returncode == 0, result.stderr
            assert subprocess.check_output([work / 'program'], cwd=ROOT, env=environment,
                                           text=True, timeout=60) == 'ready\n', name
    print('PASS the compiler stays inside its memory')


if __name__ == '__main__':
    main()
