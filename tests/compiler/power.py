#!/usr/bin/env python3
"""One to the power of NaN or infinity follows each language's own rule.

ECMAScript and Java give NaN. C, Python and Lua follow C's pow and give 1.
Every program tests constants, typed values and values of unknown type.
"""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = '''const name = (x%(any)s) => x !== x ? "nan" : String(x);
const typed = (a%(number)s, b%(number)s) => a ** b;
const open = (a%(any)s, b%(any)s) => a ** b;
const one = Number("1"), nan = Number("x"), inf = Number("Infinity");
console.log([1 ** NaN, 1 ** Infinity, (-1) ** Infinity, NaN ** 0, typed(one, nan), typed(one, inf),
  typed(-one, -inf), typed(nan, 0), open(one, nan), open(one, inf), open(-one, -inf), open(nan, 0),
  Math.pow(one, nan), Math.pow(one, inf)].map(name).join(" "));
'''
PROGRAMS = {
    'main.js': SCRIPT % {'any': '', 'number': ''},
    'main.ts': SCRIPT % {'any': ': any', 'number': ': number'},
    'Main.java': '''public class Main {
  static String label(double x) { return x != x ? "nan" : x == 1 ? "1" : "other"; }
  static double power(double a, double b) { return Math.pow(a, b); }
  public static void main(String[] args) {
    double zero = args.length, one = zero + 1, inf = one / zero, nan = inf - inf;
    System.out.println(label(Math.pow(1, 0.0 / 0.0)) + " " + label(Math.pow(1, 1.0 / 0.0))
        + " " + label(Math.pow(-1, 1.0 / 0.0)) + " " + label(Math.pow(0.0 / 0.0, 0))
        + " " + label(power(one, nan)) + " " + label(power(one, inf)) + " " + label(power(-one, -inf))
        + " " + label(power(nan, 0)));
  }
}
''',
    'main.py': '''import math

def typed(a: float, b: float) -> float:
    return a ** b

def power(a, b):
    return a ** b

def name(x):
    return "nan" if x != x else str(x)

one, nan, inf = float("1"), float("nan"), float("inf")
print(*map(name, [1.0 ** math.nan, 1.0 ** math.inf, (-1.0) ** math.inf, math.nan ** 0.0,
                  typed(one, nan), typed(one, inf), typed(-one, -inf), typed(nan, 0.0),
                  power(one, nan), power(one, inf), power(-one, -inf), power(nan, 0.0),
                  power(1, nan), power(1, inf), pow(one, nan), math.pow(one, inf)]))
''',
    'main.lua': '''local function name(x) return x ~= x and "nan" or x == 1 and "1" or "other" end
local function power(a, b) return a ^ b end
local one, inf = tonumber("1"), math.huge
local nan = inf - inf
print(name(1 ^ (0 / 0)) .. " " .. name(1 ^ math.huge) .. " " .. name((-1) ^ math.huge) .. " "
  .. name((0 / 0) ^ 0) .. " " .. name(power(one, nan)) .. " " .. name(power(one, inf)) .. " "
  .. name(power(-one, -inf)) .. " " .. name(power(nan, 0)))
''',
    'main.c': '''#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static const char *name(double x) { return x != x ? "nan" : x == 1 ? "1" : "other"; }
int main(void) {
  volatile double one = 1, zero = 0;
  double inf = one / zero, nan = inf - inf;
  printf("%s %s %s %s ", name(pow(1, NAN)), name(pow(1, INFINITY)), name(pow(-1, INFINITY)),
         name(pow(NAN, 0)));
  printf("%s %s %s %s\\n", name(pow(one, nan)), name(pow(one, inf)), name(pow(-one, -inf)),
         name(pow(nan, 0)));
  return 0;
}
''',
}
ECMASCRIPT = 'nan nan nan 1 ' * 3 + 'nan nan'
EXPECTED = {
    'main.js': ECMASCRIPT, 'main.ts': ECMASCRIPT, 'Main.java': 'nan nan nan 1 ' * 2,
    'main.py': ' '.join(['1.0'] * 16), 'main.lua': ' '.join(['1'] * 8), 'main.c': ' '.join(['1'] * 8),
}

wrong = []
with tempfile.TemporaryDirectory(prefix='power-') as temp:
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    compiler = str(ROOT / 'build/ziran-compile')
    for file, text in PROGRAMS.items():
        folder = Path(temp) / file.replace('.', '-')
        folder.mkdir()
        (folder / file).write_text(text)
        subprocess.run([compiler, 'build', file, '--target', 'native', '-o', 'program'], cwd=folder,
                       env=env, check=True, stdout=subprocess.DEVNULL)
        for kind, command in (('interpreted', [compiler, 'run', file]), ('native', [folder / 'program'])):
            result = subprocess.run(command, cwd=folder, env=env, capture_output=True, text=True, timeout=300)
            if result.returncode or result.stdout.strip() != EXPECTED[file].strip():
                wrong.append(f'{file} {kind}: {result.stdout.strip()} {result.stderr.strip()[-300:]}\n'
                             f'  expected {EXPECTED[file]}')
if wrong:
    raise SystemExit('\n'.join(wrong))
print(f'PASS powers of one in {len(PROGRAMS)} languages, interpreted and native')
