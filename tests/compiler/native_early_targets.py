#!/usr/bin/env python3
"""Native code knows a C module's functions when another module reads its data early.

The linker then gives the module a separate entry function. The emitter must
still find the setup function behind it, or every call into the module takes
the slow way.
"""
import json
import os
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get('BUILD_DIR', ROOT / 'build'))
FILES = {
    'ziran.toml': '',
    'shared.h': '#include <zx.h>\nextern int limits[4];\n',
    'pick.c': '''#include "shared.h"
int limits[4] = {3, 5, 7, 9};
zx_value pick(zx_value value) {
  if (!zxv_is_number(value)) {
    return zxv_undefined();
  }
  return value;
}
''',
    'early.c': '''#include "shared.h"
int *place = &limits[1];
zx_value second(void) {
  return zxv_number(*place);
}
''',
    'plain.c': '''#include <zx.h>
zx_value second(void) {
  return zxv_number(5);
}
''',
}
MAIN = '''import { second } from "./%s.c";
import { pick } from "./pick.c";
let sum = 0;
export function forward(value: any): any {
  return pick(value);
}
for (let i = 0; i < 100; i++) sum += forward(2);
console.log(sum, second());
'''


def run(*command, cwd):
    done = subprocess.run([str(part) for part in command], cwd=cwd, text=True,
                          capture_output=True, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)})
    if done.returncode:
        raise SystemExit(f'{command}\n{done.stderr[-2000:]}')
    return done.stdout


with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    for name, text in FILES.items():
        (work / name).write_text(text)
    for name, entries in (('plain', 1), ('early', 2)):
        (work / 'main.ts').write_text(MAIN % name)
        image = work / f'{name}.zx'
        run(BUILD / 'ziran-compile', 'build', 'main.ts', '--target', 'zx', '-o', image, cwd=work)
        output = run(BUILD / 'ziran-run', image, cwd=work)
        assert output.split() == ['200', '5'], output
        table = json.loads(run(BUILD / 'ziran-compile', 'inspect', image, '--details', cwd=work))
        functions = table['functionTable']
        pick = next(i for i, f in enumerate(functions) if f['name'] == 'pick')
        starts = [f for f in functions
                  if f['name'] == '__c_init' and f['module'] == functions[pick]['module']]
        assert len(starts) == entries, (name, starts)
        ir = work / f'{name}.ll'
        run(BUILD / 'ziran-compile', 'emit-native', image, '--functions-only', '-o', ir, cwd=work)
        forward = next(i for i, f in enumerate(functions) if f['name'] == 'forward')
        body = re.search(rf'^define [^\n]*@fn_zx_{forward}\(.*?^}}', ir.read_text(), re.M | re.S)[0]
        # A known function is called directly or named in the shared call sequence.
        assert re.search(rf'call [^\n]*@(fn|storage)_zx_{pick}[()]', body), f'{name}: pick is not known'
print('PASS native call targets of a module whose data is read early')
