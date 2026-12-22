#!/usr/bin/env python3
"""Bound the native code generated for two fixed programs: one large TypeScript
function, and Lua functions like a game's, with calls, fields and conditions."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build/ziran-compile'
# Pieces of split functions, and bytes of optimized x86-64 code. A method called with
# the result of another call is read first and gets its object after the arguments.
PIECES, CODE = 60, 195_000
# The same Lua program took 1.2 MB when every call site had its own fast path.
LUA = 500_000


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


def game(functions):
    lines = ['local view = {}', 'function draw(kind, x, y, w, h, text) return text or kind end',
             'function push(list, item) list[#list + 1] = item return #list end']
    for i in range(functions):
        lines.append(f'''function view.show{i}(state, x, y)
  local row = state.rows[{i}] or state.first
  if row.hidden and not state.all then return nil end
  draw("panel", x, y + {i}, 120, row.height, row.name)
  if row.kind == "button" or state.focus == row then
    draw("fill", x + 4, y, row.width - 8, 20, "item {i}")
    push(state.hits, row)
  end
  for n = 1, #row do
    local child = row[n]
    draw(child.kind, x + n * 12, y, child.width, row.height, child.name)
  end
  return push(state.done, {{ row = row, bottom = y + row.height }})
end''')
    return '\n'.join(lines + ['return view']) + '\n'


def code_size(clang, size, unit):
    target = unit.with_suffix('.o')
    subprocess.run([clang, '--target=x86_64-linux-gnu', '-Wno-override-module', '-Os', '-c',
                    unit, '-o', target], check=True)
    report = subprocess.check_output([size, '-A', target], text=True)
    return sum(int(n) for n in re.findall(r'^\.text\S*\s+(\d+)', report, re.M))


def emit(source):
    image, output = source.with_suffix('.zx'), source.with_suffix('.units')
    subprocess.run([COMPILER, 'source', source, '-o', image], check=True)
    subprocess.run([COMPILER, 'emit-native', image, '--functions-only', '--units', '-o', output],
                   check=True)
    return sorted(output.glob('*.ll'))


def own_unit(units):
    """The largest unit is the program; its libraries must not count."""
    return max(units, key=lambda unit: unit.stat().st_size)


def check_shared_names(units):
    """The linker keeps one of several shared helpers and prefers a runtime function
    of the same name without a word, so the runtime must never use these names."""
    prefixes = ('zx_shared_', 'try_zxu_', 'storage_zxu_')
    for unit in units:
        for name in re.findall(r'^define linkonce_odr [^@]*@([\w.]+)', unit.read_text(), re.M):
            assert name.startswith(prefixes), f'{name}: shared helpers need a prefix of their own'
    sources = [*(ROOT / 'src/zx').rglob('*.[ch]'), *(ROOT / 'src/platform').rglob('*.[ch]'),
               *(ROOT / 'modules').glob('*/*.[ch]')]
    for source in sources:
        found = re.search(r'\b(?:' + '|'.join(prefixes) + r')\w+', source.read_text(errors='replace'))
        assert not found, f'{source}: {found and found[0]} is reserved for generated code'


def main():
    clang = os.environ.get('ZIRAN_LLVM_CC') or shutil.which('clang')
    size = shutil.which('llvm-size') or shutil.which('size')
    if not clang or not size:
        raise SystemExit('native size: clang and size are required')
    with tempfile.TemporaryDirectory(prefix='ziran-native-size-') as name:
        work = Path(name)
        (work / 'main.ts').write_text(source(600))
        units = emit(work / 'main.ts')
        program = own_unit(units)
        pieces = len(re.findall(r'^define .*@zx_region_', program.read_text(), re.M))
        code = code_size(clang, size, program)
        (work / 'game.lua').write_text(game(60))
        game_units = emit(work / 'game.lua')
        lua = code_size(clang, size, own_unit(game_units))
        check_shared_names([*units, *game_units])
    print(f'native size: {pieces} pieces, {code} bytes of code; Lua: {lua} bytes')
    if pieces > PIECES or code > CODE or lua > LUA:
        raise SystemExit(f'native size: limits are {PIECES} pieces, {CODE} bytes and {LUA} Lua bytes; '
                         'reduce the generated code, or raise a limit with a measured reason')


if __name__ == '__main__':
    main()
