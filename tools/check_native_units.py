#!/usr/bin/env python3
"""Check that the native compiler writes valid LLVM code for whole apps.

    python3 tools/check_native_units.py IMAGE.zx...

Run it after a change of src/compiler/codegen/native, with the largest app at
hand, before others build with your compiler. LLVM's verifier reads every unit
of every image. It finds jumps to blocks that were never written, names that a
unit doesn't declare and values of a wrong type, which otherwise appear only
when somebody builds that app. It compiles nothing and leaves nothing behind.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
COMPILER = os.environ.get('ZIRAN_COMPILER', str(ROOT / 'build/ziran-compile'))
JOBS = 4


def verifier():
    """The llvm-as of the Clang that Ziran uses."""
    clang = os.environ.get('ZIRAN_CLANG') or 'clang'
    version = re.search(r'-\d+$', clang)
    names = ['llvm-as' + version[0]] if version else ['llvm-as', *(f'llvm-as-{n}' for n in range(24, 16, -1))]
    beside = [str(Path(clang).with_name(name)) for name in names] if '/' in clang else []
    found = next((path for path in map(shutil.which, beside + names) if path), None)
    if not found:
        sys.exit(f'{names[0]} is missing; it comes with the llvm package of the same version as Clang')
    return found


def check(program, unit):
    done = subprocess.run([program, str(unit), '-o', os.devnull], capture_output=True, text=True)
    return done.stderr.replace(str(unit), unit.name).strip() if done.returncode else ''


def main():
    if len(sys.argv) < 2 or sys.argv[1].startswith('-'):
        sys.exit(__doc__.strip())
    program, failed = verifier(), 0
    for image in sys.argv[1:]:
        with tempfile.TemporaryDirectory() as directory:
            subprocess.run([COMPILER, 'emit-native', image, '--functions-only', '--units', '-o', directory],
                           check=True, stdout=subprocess.DEVNULL, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
            units = sorted(Path(directory).glob('*.ll'))
            with ThreadPoolExecutor(JOBS) as pool:
                errors = [error for error in pool.map(lambda unit: check(program, unit), units) if error]
        failed += len(errors)
        print('\n'.join(errors[:10] + [f'{"FAIL" if errors else "PASS"} {image}: {len(units)} units, '
                                       f'{len(errors)} with errors']))
    return failed > 0


if __name__ == '__main__':
    sys.exit(main())
