#!/usr/bin/env python3
"""Prepare saved-image Math comparisons against the executing Node reference."""
import argparse
from contextlib import nullcontext
import json
import os
from pathlib import Path
import random
import tempfile

from math_sum import ROOT, run
from web_stack import prepare as operand_control


def cases():
    unary = ('abs acos acosh asin asinh atan atanh cbrt ceil clz32 cos cosh exp '
             'expm1 floor fround log log1p log2 log10 round sign sin sinh sqrt '
             'tan tanh trunc').split()
    values = [
        'NaN', 'Infinity', '-Infinity', '0', '-0', '5e-324', '-5e-324',
        '2.2250738585072014e-308', '1.7976931348623157e308',
        '-1.7976931348623157e308', '-1', '1', '-0.5', '0.5',
        '-1.5', '1.5', '0.49999999999999994', '-0.49999999999999994',
        '1.0000000000000002', '0.9999999999999999', '4294967295',
        '4294967296', '9007199254740991', '9007199254740992',
        'undefined', 'null', 'true', 'false', '""', '" -0 "', '"43"',
        '"0x20000000000001"', '"0b101011"', '"1e309"', '"invalid"',
        '[]', '[43]', '[1,2]',
    ]
    rng = random.Random(0x4D415448)
    values += [repr(rng.uniform(-50, 50)) for _ in range(32)]
    values += [repr(rng.uniform(-1, 1) * 2.0 ** rng.randrange(-1000, 1000))
               for _ in range(32)]
    rows = [(method, [value]) for method in unary for value in values]
    rows += [(method, []) for method in unary]
    for method in ('atan2', 'pow', 'imul'):
        rows += [(method, [left, right])
                 for left in values[:24] for right in values[:24]]
        rows += [(method, [left, right]) for left, right in
                 zip(values[24:], reversed(values[24:]))]
        rows += [(method, []), (method, ['1'])]
    for method in ('min', 'max', 'hypot'):
        rows += [(method, args) for args in
                 ([], ['-0'], ['0', '-0'], ['-0', '0'], ['NaN', 'Infinity'],
                  ['Infinity', 'NaN'], ['3', '4'], ['1e308', '1e308'],
                  ['5e-324', '5e-324'], ['"3"', 'true', 'null'],
                  values[:24], values[24:])]
        rows += [(method, [repr(rng.uniform(-1e5, 1e5))
                           for _ in range(rng.randrange(1, 12))])
                 for _ in range(64)]
    return rows


def main(artifacts=None):
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache')) / 'ziran/tests'
    cache.mkdir(parents=True, exist_ok=True)
    context = nullcontext(artifacts) if artifacts else tempfile.TemporaryDirectory(
        prefix='js-math-differential-', dir=cache)
    with context as directory:
        work = Path(directory).resolve()
        work.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ, TMPDIR=str(work), ZIRAN_ROOT=str(ROOT))
        rows = cases()
        literals = ',\n'.join('[' + json.dumps(method) + ',[' + ','.join(args) + ']]'
                             for method, args in rows)
        (work / 'cases.mjs').write_text('export const cases = [\n' + literals + '\n];\n')
        source = work / 'source.mjs'
        source.write_text('''import {print} from "ziran";
import {cases} from "./cases.mjs";
function encode(value) {
  if (Number.isNaN(value)) return "NaN";
  if (Object.is(value, -0)) return "-0";
  if (value === Infinity) return "+Infinity";
  if (value === -Infinity) return "-Infinity";
  return value;
}
export function evaluate() {
  const results = [];
  for (const row of cases) results.push(encode(Math[row[0]](...row[1])));
  return results;
}
export function main() { print(JSON.stringify(evaluate())); }
''')
        image = work / 'differential.zx'
        native = work / 'differential-native'
        run('build/ziran-compile', 'build', source, '-o', image, env=env)
        run('build/ziran-compile', 'build', image, '--target', 'native', '-o', native, env=env)
        assert (ROOT / 'build/zx-reader.wasm').exists(), \
            'Build the current production reader before this test'
        driver = work / 'driver.ts'
        driver.write_text(f'''import {{decode}} from "{ROOT}/src/zx/format.ts";
import {{installReader}} from "{ROOT}/src/zx/reader.ts";
import reader from "{ROOT}/build/zx-reader.wasm";
import {{Runtime}} from "{ROOT}/src/platform/web/runtime.ts";
import {{cases}} from "./cases.mjs";
import fs from "node:fs";
import path from "node:path";
import {{spawnSync}} from "node:child_process";
import {{verifyMath}} from "{ROOT}/tests/zx-image/js_math_compare.mjs";
installReader(reader);
const directory=path.resolve(process.argv[2]);
function encode(value) {{
  if(Number.isNaN(value)) return "NaN";
  if(Object.is(value,-0)) return "-0";
  if(value===Infinity) return "+Infinity";
  if(value===-Infinity) return "-Infinity";
  return value;
}}
const expected=cases.map(([method,args])=>encode(Math[method](...args)));
const reference={{methods:cases.map(([method])=>method),expected}};
fs.writeFileSync(path.join(directory,"math-reference.json"),JSON.stringify(reference));
function verify(name,actual) {{
  verifyMath(name,actual,reference);
}}
for(const [name,command,args] of [
  ["core",path.join(directory,"zx-core"),[path.join(directory,"differential.zx")]],
  ["native",path.join(directory,"differential-native"),[]]
]) {{
  const result=spawnSync(command,args,{{encoding:"utf8",timeout:180000,maxBuffer:8*1024*1024}});
  if(result.error || result.status!==0) throw Error(name+": "+result.error+" "+result.stderr);
  verify(name,JSON.parse(result.stdout));
}}
const program=decode(fs.readFileSync(path.join(directory,"differential.zx")));
const output=[];
const runtime=new Runtime(program,{{write(text){{output.push(text)}}}});
await runtime.start();
verify("Node runtime",JSON.parse(output.join("")));
''')
        bundle = work / 'driver.mjs'
        run('node_modules/.bin/esbuild', driver, '--bundle', '--platform=node',
            '--format=esm', '--target=node22', '--loader:.wasm=binary',
            '--outfile=' + str(bundle), env=env)
        web = work / 'differential'
        web.mkdir(exist_ok=True)
        run('build/ziran-compile', 'build', image, '--target', 'web',
            '-o', web / 'client', env=env)
        operand_control(work, env)
        if artifacts:
            print('Prepared ' + str(len(rows)) + ' Math reference cases: ' + str(work))
            return
        # The default path executes locally; --prepare supports artifact-only target transfer.
        (work / 'zx-core').symlink_to(ROOT / 'build/zx-core')
        print(run('node', bundle, work, env=env).strip())
        browser = ROOT / 'tests/zx-image/js_math_browser.mjs'
        print(run(ROOT / 'tools/private-display', 'node', browser, work, 'differential',
                  work / 'math-reference.json', env=env).strip())
        print(run(ROOT / 'tools/private-display', 'node', browser, work, 'operands', env=env).strip())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare', type=Path, help='build artifacts without executing them')
    main(parser.parse_args().prepare)
