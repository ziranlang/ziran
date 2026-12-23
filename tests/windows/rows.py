#!/usr/bin/env python3
"""Check that a Windows program takes memory for its scene as the scene grows.

Windows charges a process for all the memory it was given, used or not. The tables
of a scene are reserved for BUNDLE_MAX_NODE elements and get memory as they fill,
and the tables of each element are no static arrays. tests/windows/rows/main.tsx
doubles its rows each frame up to ROWS and then ends: built with 20000 rows it must
fill every table past many steps and end cleanly, built with 10 rows it must stay
small. Under Wine the program runs on a private display; Wine's figures for the
charged memory say nothing about Windows, so only the steps are checked there."""

import argparse
import ctypes
import os
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/windows/rows/main.tsx'
WINE = os.name != 'nt'
# Before, the Bundle alone was 214 MB and the static tables 70 MB, charged at the
# start. A window of ten rows now takes about 75 MB; the rest is room for drivers.
SMALL_LIMIT = 220 << 20
BSS_LIMIT = 16 << 20


def windows(value):
    text = Path(value).resolve().as_posix()
    return 'Z:' + text if WINE else text


def bss_size(program):
    data = program.read_bytes()
    header = struct.unpack_from('<I', data, 60)[0]
    sections, optional = struct.unpack_from('<H12xH', data, header + 6)
    table = header + 24 + optional
    for i in range(sections):
        name, virtual_size = struct.unpack_from('<8sI', data, table + 40 * i)
        if name.rstrip(b'\0') == b'.bss':
            return virtual_size
    return 0


class Counters(ctypes.Structure):
    _fields_ = [('cb', ctypes.c_uint32), ('PageFaultCount', ctypes.c_uint32),
                *((name, ctypes.c_size_t) for name in (
                    'PeakWorkingSetSize', 'WorkingSetSize', 'QuotaPeakPagedPoolUsage',
                    'QuotaPagedPoolUsage', 'QuotaPeakNonPagedPoolUsage',
                    'QuotaNonPagedPoolUsage', 'PagefileUsage', 'PeakPagefileUsage',
                    'PrivateUsage'))]


def peak_charge(process):
    """The most memory that Windows charged the ended process for."""
    counters = Counters(cb=ctypes.sizeof(Counters))
    psapi = ctypes.WinDLL('psapi')
    psapi.GetProcessMemoryInfo.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint32]
    if not psapi.GetProcessMemoryInfo(int(process._handle), ctypes.byref(counters),
                                      counters.cb):
        raise SystemExit('GetProcessMemoryInfo failed')
    return counters.PeakPagefileUsage


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--toolchain', type=Path,
                        default=Path.home() / '.cache/ziran/windows-toolchain',
                        help='directory tests/windows/toolchain.py fills')
    parser.add_argument('--build-dir', type=Path, default=ROOT / 'build',
                        help='directory holding ziran-compile.exe')
    options = parser.parse_args()
    if not (options.build_dir / 'ziran-compile.exe').is_file():
        parser.error('Build ziran-compile.exe with make compiler-windows first')
    cc = options.toolchain / 'w64devkit/bin/gcc.exe'
    clang = options.toolchain / 'llvm/bin/clang.exe'
    if not cc.is_file() or not clang.is_file():
        parser.error(f'missing {cc} or {clang}; run tests/windows/toolchain.py first')
    with tempfile.TemporaryDirectory(prefix='ziran-rows-', ignore_cleanup_errors=True) as folder:
        check(Path(folder), options.build_dir.resolve(), windows(cc), windows(clang))


def check(work, build_dir, cc, clang):
    env = dict(os.environ, ZIRAN_ROOT=windows(ROOT), BUILD_DIR=windows(build_dir),
               ZIRAN_WINDOWS_CC=cc, ZIRAN_CLANG=clang, LOCALAPPDATA=windows(work / 'cache'),
               HARMONY_DESKTOP_RECOVERY='0')
    (work / 'cache').mkdir()
    if WINE:
        env.update(WINEPREFIX=str(work / 'wine'), WINEDEBUG='-all')
        for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY'):
            env.pop(name, None)
    source = FIXTURE.read_text('utf-8')
    assert 'const ROWS = 20000;' in source

    def build(name, rows):
        app = work / name
        app.mkdir()
        (app / 'main.tsx').write_text(source.replace('20000', str(rows)), 'utf-8')
        command = [*(['wine'] if WINE else []), windows(build_dir / 'ziran-compile.exe'),
                   'build', 'main.tsx', '--target', 'windows', '-o', 'build/rows']
        result = subprocess.run(command, cwd=app, env=env, capture_output=True,
                                text=True, errors='replace', timeout=900)
        if result.returncode:
            raise SystemExit(result.stdout[-3000:] + result.stderr[-3000:])
        program, = (app / 'build').glob('rows*.exe')
        return program

    def run(program, rows):
        prefix = [str(ROOT / 'tools/private-display'), 'wine'] if WINE else []
        process = subprocess.Popen([*prefix, str(program)], cwd=program.parent, env=env,
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                   text=True, errors='replace')
        try:
            output, _ = process.communicate(timeout=180)
        except subprocess.TimeoutExpired:
            process.kill()
            output, _ = process.communicate()
        assert process.returncode == 0 and f'rows: {rows}' in output, \
            f'{program.name} ended with {process.returncode}:\n{output[-3000:]}'
        return None if WINE else peak_charge(process)

    small, large = build('small', 10), build('large', 20000)
    bss = bss_size(small)
    print(f'.bss {bss / 2**20:.1f} MB')
    assert bss < BSS_LIMIT, 'static tables are back in .bss'
    for program, rows in ((small, 10), (large, 20000)):
        peak = run(program, rows)
        print(f'{rows:6} rows: ended cleanly' +
              ('' if peak is None else f', at most {peak / 2**20:.1f} MB charged'))
        if peak is not None and rows == 10:
            assert peak < SMALL_LIMIT, 'a small window is charged for a full scene'


if __name__ == '__main__':
    main()
