#!/usr/bin/env python3
"""ziran/javascript/operands gives Node's result for numbers, booleans, text and missing values, and an error for the rest."""
import math
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
OPERATORS = {'+': 'add', '-': 'subtract', '*': 'multiply', '/': 'divide', '%': 'remainder', '**': 'power',
             '<': 'less', '<=': 'lessEqual', '>': 'greater', '>=': 'greaterEqual'}
SHARED = '''
export const plain = [undefined, null, true, false, 0, -0, 1, -1, 2.5, 7, 1e21, NaN, Infinity, -Infinity];
const wrong = [{}, [1], { valueOf: () => 1 }, 5n, Symbol("s"), (x) => x];
const show = (v) => (Object.is(v, -0) ? "-0" : typeof v + " " + String(v));
export function run(operators, join, error) {
  const out = [], texts = [...plain, "", "a", "7"];
  for (const [name, f] of operators) {
    for (const a of plain) for (const b of plain) out.push(show(a) + " " + name + " " + show(b) + " = " + show(f(a, b)));
    for (const w of [...wrong, "text"])
      for (const f2 of [() => f(1, w), () => f(w, 1)]) out.push(name + " " + typeof w + " " + error(f2, (name[0] === ">" || name === "<=" ? "<" : name) + " on a value of type " + typeof w));
  }
  for (const a of texts) for (const b of texts) out.push(show(a) + " join " + show(b) + " = " + show(join(a, b)));
  for (const w of wrong)
    for (const f2 of [() => join("t", w), () => join(w, "t")]) out.push("join " + typeof w + " " + error(f2, "+ on a value of type " + typeof w));
  return out.join("\\n");
}
'''


def matches(want, got):
    """ECMAScript leaves the last place of ** to the implementation."""
    a, b = want.rsplit(' ', 1), got.rsplit(' ', 1)
    return want == got or ('**' in want and a[0] == b[0] and '=' in want
                           and math.isclose(float(a[1]), float(b[1]), rel_tol=4e-16))


with tempfile.TemporaryDirectory(prefix='operands-') as temp:
    temp = Path(temp)
    (temp / 'package.json').write_text('{"type": "module"}')
    (temp / 'shared.js').write_text(SHARED)
    (temp / 'node.js').write_text(
        'import { run } from "./shared.js";\nconsole.log(run(['
        + ', '.join(f'["{op}", (a, b) => a {op} b]' for op in OPERATORS)
        + '], (a, b) => a + b, () => "TypeError"));\n')
    (temp / 'main.js').write_text(
        'import { print } from "ziran";\nimport { run } from "./shared.js";\nimport { join, '
        + ', '.join(OPERATORS.values()) + ' } from "ziran/javascript/operands";\n'
        'function error(f, text) {\n  try {\n    f();\n  } catch (e) {\n'
        '    return e.message === text ? e.name : e.message;\n  }\n  return "no error";\n}\n'
        'export function main() {\n  print(run([' + ', '.join(f'["{op}", {name}]' for op, name in OPERATORS.items())
        + '], join, error));\n}\n')
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    compiler = str(ROOT / 'build/ziran-compile')
    expected = subprocess.run(['node', 'node.js'], cwd=temp, check=True, capture_output=True, text=True).stdout
    subprocess.run([compiler, 'build', 'main.js', '--target', 'native', '-o', 'program'], cwd=temp, env=env,
                   check=True, stdout=subprocess.DEVNULL)
    for kind, command in (('interpreted', [compiler, 'run', 'main.js']), ('native', [str(temp / 'program')])):
        result = subprocess.run(command, cwd=temp, env=env, capture_output=True, text=True, timeout=300)
        assert result.returncode == 0, (kind, result.stderr[-2000:])
        for want, got in zip(expected.splitlines(), result.stdout.splitlines()):
            assert matches(want, got), f'{kind}: Node {want}   here {got}'
        assert expected.count('\n') == result.stdout.count('\n'), kind
print(f'PASS {len(expected.splitlines())} operand cases, interpreted and native')
