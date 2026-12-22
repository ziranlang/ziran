#!/usr/bin/env python3
"""Bound the native code generated for one fixed program with a large function."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build/ziran-compile'
# Pieces of split functions, and bytes of optimized x86-64 code.
PIECES, CODE = 60, 300_000


def source(calls):
    lines = ['type Row = { id: number; name: string; next: (a: any, b: any, c: any, d: any) => any };',
             'function build(row: Row, use: (...values: any[]) => any): any {', '  let last: any = row;']
    for i in range(calls):
        lines.append(f'  last = row.next(last, row.name, "item {i}", use(row.id, {i}, last));')
        if i % 8 == 0:
            lines.append(f'  if (last === row.name) last = use("branch {i}", row);')
    lines += ['  return last;', '}',
              'const row: Row = { id: 1, name: "row", next: (a, b, c, d) => d };',
              '// No console: a library must not count toward the limits.',
              'export const result: any = build(row, (...values: any[]) => values.length);']
    return '\n'.join(lines) + '\n'


def main():
    clang = os.environ.get('ZIRAN_LLVM_CC') or shutil.which('clang')
    size = shutil.which('llvm-size') or shutil.which('size')
    if not clang or not size:
        raise SystemExit('native size: clang and size are required')
    with tempfile.TemporaryDirectory(prefix='ziran-native-size-') as name:
        work = Path(name)
        (work / 'main.ts').write_text(source(600))
        subprocess.run([COMPILER, 'source', work / 'main.ts', '-o', work / 'main.zx'], check=True)
        subprocess.run([COMPILER, 'emit-native', work / 'main.zx', '--functions-only', '--units',
                        '-o', work / 'units'], check=True)
        units = sorted((work / 'units').glob('*.ll'))
        pieces = sum(len(re.findall(r'^define .*@zx_region_', unit.read_text(), re.M)) for unit in units)
        code = 0
        for unit in units:
            target = unit.with_suffix('.o')
            subprocess.run([clang, '--target=x86_64-linux-gnu', '-Wno-override-module', '-Os', '-c',
                            unit, '-o', target], check=True)
            report = subprocess.check_output([size, '-A', target], text=True)
            code += sum(int(n) for n in re.findall(r'^\.text\S*\s+(\d+)', report, re.M))
    print(f'native size: {pieces} pieces, {code} bytes of code')
    if pieces > PIECES or code > CODE:
        raise SystemExit(f'native size: limits are {PIECES} pieces and {CODE} bytes; '
                         'reduce the generated code, or raise a limit with a measured reason')


if __name__ == '__main__':
    main()
