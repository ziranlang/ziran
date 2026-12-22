#!/usr/bin/env python3
"""ziran/javascript/operators gives Node's result, error and conversion order for every pair of kinds of values."""
import math
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BINARY = {'+': 'add', '-': 'subtract', '*': 'multiply', '/': 'divide', '%': 'remainder', '**': 'power',
          '&': 'bitAnd', '|': 'bitOr', '^': 'bitXor', '<<': 'shiftLeft', '>>': 'shiftRight',
          '>>>': 'unsignedRight', '<': 'less', '<=': 'lessEqual', '>': 'greater', '>=': 'greaterEqual',
          '==': 'equal'}
UNARY = {'-': 'negate', '+': 'numeric', '~': 'invert'}


def matches(want, got):
    """ECMAScript leaves the last place of ** to the implementation."""
    if want == got:
        return True
    a, b = want.split(': ', 1), got.split(': ', 1)
    if ' ** ' not in want or a[0] != b[0]:
        return False
    (x, *log), (y, *other) = a[1].split(' ', 1), b[1].split(' ', 1)
    try:
        return log == other and math.isclose(float(x), float(y), rel_tol=4e-16)
    except ValueError:
        return False


names = sorted([*BINARY.values(), *UNARY.values()])

with tempfile.TemporaryDirectory(prefix='operators-') as temp:
    temp = Path(temp)
    shutil.copy(ROOT / 'tests/compiler/operators/cases.js', temp / 'cases.js')
    (temp / 'package.json').write_text('{"type": "module"}')
    (temp / 'node.js').write_text(
        'import { run } from "./cases.js";\nconsole.log(run(['
        + ', '.join(f'["{op}", (a, b) => a {op} b]' for op in BINARY) + '], ['
        + ', '.join(f'["{op}", (a) => {op}a]' for op in UNARY) + ']).join("\\n"));\n')
    (temp / 'main.js').write_text(
        'import { print } from "ziran";\nimport { run } from "./cases.js";\n'
        'import { installOperators, ' + ', '.join(names) + ' } from "ziran/javascript/operators";\n'
        'export function main() {\n  installOperators(Symbol.toPrimitive, BigInt);\n  print(run(['
        + ', '.join(f'["{op}", {name}]' for op, name in BINARY.items()) + '], ['
        + ', '.join(f'["{op}", {name}]' for op, name in UNARY.items()) + ']).join("\\n"));\n}\n')
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    compiler = str(ROOT / 'build/ziran-compile')
    expected = subprocess.run(['node', 'node.js'], cwd=temp, check=True, capture_output=True, text=True).stdout
    subprocess.run([compiler, 'build', 'main.js', '--target', 'native', '-o', 'program'], cwd=temp, env=env,
                   check=True, stdout=subprocess.DEVNULL)
    for kind, command in (('interpreted', [compiler, 'run', 'main.js']), ('native', [str(temp / 'program')])):
        result = subprocess.run(command, cwd=temp, env=env, capture_output=True, text=True, timeout=600)
        assert result.returncode == 0, (kind, result.stderr[-2000:])
        wrong = [(want, got) for want, got in zip(expected.splitlines(), result.stdout.splitlines()) if not matches(want, got)]
        for want, got in wrong[:40]:
            print(f'{kind}: Node {want}   here {got.split(": ", 1)[-1]}')
        assert not wrong and expected.count('\n') == result.stdout.count('\n'), (kind, len(wrong))
print(f'PASS {len(expected.splitlines())} operator cases as in Node, interpreted and native')
