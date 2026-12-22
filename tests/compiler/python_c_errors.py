#!/usr/bin/env python3
"""Python catches errors of C modules and of the runner by their own class."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = os.environ.get('ZIRAN_COMPILER', str(ROOT / 'build/ziran-compile'))
MODULE = '''#include <zx.h>
static zx_value raise_type(void) { zxv_throw(zxv_type_error(zx("from C"))); return zx(0); }
static zx_value raise_range(void) { zxv_throw(zxv_range_error(zx("from C"))); return zx(0); }
static zx_value raise_depth(void) {
  zxv_throw(zxv_range_error(zx("stack overflow (function call depth exceeded)")));
  return zx(0);
}
static zx_value engine(zx_value o) { return zxv_call0(o); }
static void zx_module_init(void) {
  zxv_export("raise_type", zxv_callback(raise_type));
  zxv_export("raise_range", zxv_callback(raise_range));
  zxv_export("raise_depth", zxv_callback(raise_depth));
  zxv_export("engine", zxv_callback(engine));
}
'''
MAIN = '''from errors_module import raise_type, raise_range, raise_depth, engine
for f, kind, other in ((raise_type, TypeError, ValueError), (raise_range, ValueError, TypeError),
                       (raise_depth, RecursionError, ValueError),
                       (lambda: engine(5), TypeError, ValueError)):
    try:
        try:
            f()
        except other:
            print("wrong class")
    except kind as e:
        print(type(e).__name__, isinstance(e, kind), isinstance(e, other), len(e.args), repr(e))
try:
    raise_type()
finally:
    print("finally")
'''
EXPECTED = '''TypeError True False 1 TypeError('from C')
ValueError True False 1 ValueError('from C')
RecursionError True False 1 RecursionError('maximum recursion depth exceeded')
TypeError True False 1 TypeError('value is not callable')
finally
'''

with tempfile.TemporaryDirectory(prefix='ziran-python-errors-') as directory:
    folder = Path(directory)
    (folder / 'errors_module.c').write_text(MODULE)
    (folder / 'main.py').write_text(MAIN)
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    native = folder / 'main'
    subprocess.run([COMPILER, 'build', folder / 'main.py', '--target', 'native', '-o', native],
                   check=True, env=env, capture_output=True)
    for command in ([COMPILER, 'run', folder / 'main.py'], [native]):
        result = subprocess.run(command, env=env, capture_output=True, text=True)
        assert result.stdout == EXPECTED, result.stdout + result.stderr
        assert result.returncode and 'from C' in result.stderr, result
print('PASS Python catches C errors by class, interpreted and native')
