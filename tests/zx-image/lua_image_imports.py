#!/usr/bin/env python3
"""A package written in Lua gives other languages the same values from its image
as from its source.

The programs read fields, list items and lengths, call functions with and
without callbacks, and write a field. Two images work together, and an image
works next to Lua source. The C part imports an image whose functions choose a
whole number on two paths. A module written in C returns a Lua table to programs
that contain no Lua source.
"""

import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

LIBRARY = '''local M = { name = "lib", list = { 10, 20, 30 }, zero = 0 }
M.__index = M
function M.half(x) return x / 2 end
function M.each(f) return f(5) + 1 end
function M.new(v) return setmetatable({ v = v }, M) end
return M
'''
OTHER = '''local O = {}
function O.twice(x) return x * 2 end
function O.name(t) return t.name .. "!" end
return O
'''
USE = '''import library from "./library.%s";
console.log(library.half(4), library.name, library.list.length, library.list[1], library.zero);
console.log(library.each((x) => x * 2), "half" in library, library.missing === undefined);
library.name = "new";
console.log(library.name, library.new(7).v);
'''
VALUES = '2 lib 3 20 0\n11 true true\nnew 7\n'
BOTH = '''import library from "./library.%s";
import other from "./other.zx";
console.log(library.half(4), other.twice(4), other.name(library));
'''
NUMBERS = '''#include <zx.h>
static int choose(double a, double b) {
  int r = 0;
  if (a == 0.0) goto yes;
  if (b != 7.0) goto no;
yes:
  r = -5;
no:
  return r;
}
static unsigned large(double a) {
  unsigned r = 4000000000u;
  if (a > 1.0) r = 3u;
  return r;
}
static int logic(double a, double b) {
  return (a == 1.0 || b == 2.0) + 10 * (a > 0.0 && !(b > 5.0));
}
static zx_value run(zx_value a, zx_value b) {
  double x = zxv_as_number(a), y = zxv_as_number(b);
  return zxv_number(choose(x, y) * 1000.0 + large(x) + logic(x, y) / 100.0);
}
static void zx_module_init(void) { zxv_export("run", zxv_callback(run)); }
'''
CHOICES = '''import { run } from "./numbers.%s";
console.log(run(0, 1), run(3, 7), run(3, 3), run(1, 2));
'''
C_READS = '''#include <zx.h>
int main(void) {
  zx_value library = zx_import("./library.%s", "default");
  zx_value list = zxv_get(library, zxv_string("list"));
  zxv_print(zxv_call1(zxv_get(library, zxv_string("half")), zxv_number(4)));
  zxv_print(zxv_get(library, zxv_string("zero")));
  zxv_print(zxv_get(list, zxv_number(1)));
  zxv_print(zxv_number(zxv_length(list)));
  zxv_set(library, zxv_string("name"), zxv_string("new"));
  zxv_print(zxv_get(library, zxv_string("name")));
  return 0;
}
'''
TABLES = '''#include <zx.h>
static zx_value make(void) {
  zx_value table = zxv_call0(zx_import("ziran/lua/base.c", "globals"));
  zx_value set = zx_import("ziran/lua/lua.c", "foreign_set");
  zxv_call3(set, table, zxv_string("name"), zxv_string("table"));
  zxv_call3(set, table, zxv_string("size"), zxv_number(3));
  return table;
}
static void zx_module_init(void) { zxv_export("make", zxv_callback(make)); }
'''
TABLE_TS = '''import { make } from "./tables.c";
const table: any = make();
table.size = table.size + 1;
console.log(table.name, table.size, table.missing === undefined);
'''
TABLE_PY = '''from tables import make
table = make()
table.size = table.size + 1
print(table.name, table.size)
'''
LISTS = '''import library from "./library.%s";
const list%s = library.list;
let sum = 0;
for (const item of list) {
  sum += item;
}
const [first, ...rest] = list;
console.log(sum, first, rest.length, [...list].join(), list.includes(20), Math.max(...list));
console.log(list.map((x) => x + 1).join(), list.length, list[2]);
'''
LISTED = '60 10 2 10,20,30 true 30\n11,21,31 3 30\n'
CHOSEN = '3999995000 -4997 3.1 4000000000.11\n'


def main():
    env = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}
    with tempfile.TemporaryDirectory(prefix='lua-image-') as scratch:
        work = Path(scratch)
        (work / 'ziran.toml').touch()

        def tool(*args):
            result = subprocess.run([str(a) for a in args], cwd=ROOT, env=env,
                                    capture_output=True, text=True, timeout=120)
            assert not result.returncode, f'{args}: {result.stdout}{result.stderr}'
            return result.stdout

        def build(name, text, extension):
            source = work / f'{name}.{extension}'
            source.write_text(text)
            tool('build/ziran-compile', 'build', source, '-o', work / f'{name}.zx')

        build('library', LIBRARY, 'lua')
        build('other', OTHER, 'lua')
        build('numbers', NUMBERS, 'c')
        (work / 'tables.c').write_text(TABLES)
        cases = [('js', USE % 'lua', VALUES), ('js', USE % 'zx', VALUES),
                 ('js', BOTH % 'lua', '2 8 lib!\n'), ('js', BOTH % 'zx', '2 8 lib!\n'),
                 ('ts', (USE % 'zx').replace('(x)', '(x: number)'), VALUES),
                 ('ts', CHOICES % 'c', CHOSEN), ('ts', CHOICES % 'zx', CHOSEN),
                 ('c', C_READS % 'lua', '2\n0\n20\n3\nnew\n'),
                 ('c', C_READS % 'zx', '2\n0\n20\n3\nnew\n'),
                 ('js', LISTS % ('lua', ''), LISTED), ('js', LISTS % ('zx', ''), LISTED),
                 ('ts', LISTS % ('lua', ': number[]'), LISTED),
                 ('ts', LISTS % ('zx', ': number[]'), LISTED),
                 ('ts', TABLE_TS, 'table 4 true\n'), ('py', TABLE_PY, 'table 4\n')]
        for i, (extension, text, expected) in enumerate(cases):
            build(f'use{i}', text, extension)
            output = tool('build/ziran-run', work / f'use{i}.zx')
            assert output == expected, (extension, text, output)
    print(f'PASS Lua and C images: {len(cases)} programs in TypeScript, JavaScript, C and Python')


if __name__ == '__main__':
    main()
