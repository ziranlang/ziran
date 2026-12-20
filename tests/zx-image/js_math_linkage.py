#!/usr/bin/env python3
"""Saved-image checks for binding-selected ECMAScript Math dependencies."""
import argparse
from contextlib import nullcontext
import json
import os
from pathlib import Path
import tempfile

from math_sum import ROOT, run


CASES = {
    'plain': (False, 'entry.mjs', {
        'entry.mjs': '''import {print} from "ziran";
const box = {Math: 43};
export function main() { print(box.Math); }
''',
    }),
    'type-only': (False, 'entry.ts', {
        'entry.ts': '''import {print} from "ziran";
type Namespace = typeof Math;
export function main(): void { print(43); }
''',
    }),
    'shadow': (False, 'entry.ts', {
        'entry.ts': '''import {print} from "ziran";
function local(Math: {abs(value: number): number}): number { return Math.abs(43); }
function headless(globalThis: {Math: number}): number { return globalThis.Math; }
export function main(): void {
  const Math = {abs(value: number): number { return value; }};
  if(local(Math) !== 43 || headless({Math: 43}) !== 43) throw Error("shadow");
  try { throw 43; } catch (Math) { if(Math !== 43) throw Error("catch"); }
  for (const Math of [43]) { if(Math !== 43) throw Error("loop"); }
  print(43);
}
''',
    }),
    'import-shadow': (False, 'entry.mjs', {
        'value.mjs': 'export const value = {abs(value) {return value;}};\n',
        'entry.mjs': '''import {print} from "ziran";
import {value as Math} from "./value.mjs";
export function main() { print(Math.abs(43)); }
''',
    }),
    'dynamic': (True, 'entry.mjs', {
        'entry.mjs': '''import {print} from "ziran";
const namespace = Math;
function select(names) { return names[0]; }
export function main() {
  const method = select(["abs"]);
  print(namespace[method](-43));
}
''',
    }),
    'headless': (True, 'entry.ts', {
        'entry.ts': '''import {print} from "ziran";
const Math = {abs(value: number): number {return value;}};
const namespace = globalThis.Math;
export function main(): void {
  if(namespace !== globalThis["Math"] || namespace.abs(-43) !== 43 || Math.abs(-43) !== -43)
    throw Error("headless binding");
  print(43);
}
''',
    }),
    'cross-module': (True, 'entry.mjs', {
        'provider.mjs': '''const namespace = Math;
const original = namespace.abs;
export function evaluate(value) { return original(value); }
export function shared() { return namespace; }
''',
        'entry.mjs': '''import {print} from "ziran";
import {evaluate, shared} from "./provider.mjs";
export function main() {
  if(shared() !== shared() || evaluate(-43) !== 43) throw Error("shared module");
  print(43);
}
''',
    }),
    'cycle': (True, 'entry.mjs', {
        'provider.mjs': '''import {marker} from "./entry.mjs";
export function evaluate() { return Math.abs(-marker()); }
''',
        'entry.mjs': '''import {print} from "ziran";
import {evaluate} from "./provider.mjs";
export function marker() { return 43; }
export function main() { print(evaluate()); }
''',
    }),
    'mutation': (True, 'entry.mjs', {
        'entry.mjs': '''import {print} from "ziran";
const original = Math.abs;
Math.abs = function() { return 43; };
export function main() {
  if(original(-43) !== 43 || Math.abs(0) !== 43) throw Error("mutation");
  print(43);
}
''',
    }),
}

for uses_math in (False, True):
    namespace = 'Math' if uses_math else '{abs(value) { return -value; }}'
    CASES['dynamic-import-math' if uses_math else 'dynamic-import-plain'] = (
        uses_math, 'entry.mjs', {
            'provider.mjs': 'import {marker} from "./entry.mjs";\n'
                            'const namespace = ' + namespace + ';\n'
                            'export function evaluate() { return namespace.abs(-marker()); }\n',
            'entry.mjs': '''import {print} from "ziran";
export function marker() { return 43; }
export async function main() {
  const first = await import("./provider.mjs");
  const second = await import("./provider.mjs");
  if(first !== second) throw Error("dynamic namespace identity");
  print(first.evaluate());
}
''',
        })


def main(artifacts=None):
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache')) / 'ziran/tests'
    cache.mkdir(parents=True, exist_ok=True)
    context = nullcontext(artifacts) if artifacts else tempfile.TemporaryDirectory(
        prefix='js-math-linkage-', dir=cache)
    with context as directory:
        work = Path(directory).resolve()
        work.mkdir(parents=True, exist_ok=True)
        dependency = work / 'javascript'
        if not dependency.exists():
            dependency.symlink_to(ROOT / 'modules/javascript', target_is_directory=True)

        def package(source, name):
            (source / 'zx-package.json').write_text(json.dumps({
                'format': 1, 'name': 'ziran/math-linkage-' + name,
                'license': 'BSD-3-Clause',
                'dependencies': {'ziran/javascript': 'latest'},
            }))

        env = dict(os.environ, TMPDIR=str(work), ZIRAN_ROOT=str(ROOT))
        manifest = []
        for name, (math, entry, files) in CASES.items():
            source = work / name
            source.mkdir(exist_ok=True)
            package(source, name)
            for filename, text in files.items():
                (source / filename).write_text(text)
            image, native = work / (name + '.zx'), work / (name + '-native')
            run('build/ziran-compile', 'build', source / entry, '-o', image, env=env)
            run('build/ziran-compile', 'build', image, '--target', 'native', '-o', native, env=env)
            manifest.append({'name': name, 'math': int(math), 'run': True,
                             'adapter': 'package://ziran/javascript/math.c'})
        for math in (False, True):
            name = 'webmath' if math else 'webplain'
            source = work / (name + '-source')
            source.mkdir(exist_ok=True)
            (source / 'index.html').write_text('''<!doctype html><meta charset="utf-8">
<script type="module">
import {probe} from "./a.mjs";
probe().then(value => { if(value !== 43) throw Error("web result"); console.log(value); });
</script>
''')
            value = 'globalThis["Math"]' if math else '{abs(value) { return -value; }}'
            (source / 'a.mjs').write_text('import {again} from "./b.mjs";\n'
                                         'export const namespace = ' + value + ';\n'
                                         'export function probe() { return again(); }\n')
            # The back edge is compiled while a.mjs is still being bound. The
            # emitted dynamic import must retain its final module identity.
            (source / 'b.mjs').write_text('''import {namespace} from "./a.mjs";
export async function again() {
  const current = await import("./a.mjs");
  if(current.namespace !== namespace) throw Error("dynamic module identity");
  return current.namespace.abs(-43);
}
''')
            image = work / (name + '.zx')
            run('build/ziran-compile', 'build', source / 'index.html', '-o', image, env=env)
            web = work / name
            web.mkdir(exist_ok=True)
            run('build/ziran-compile', 'build', image, '--target', 'web', '-o', web / 'client', env=env)
            (work / (name + '.txt')).write_text('43\n')
            manifest.append({'name': name, 'math': int(math), 'run': False,
                             'adapter': os.path.relpath(ROOT / 'modules/javascript/math.c', source)})
        reader = ROOT / 'build/zx-reader.wasm'
        assert reader.exists(), 'Build the current production reader before this test'
        driver = work / 'driver.ts'
        driver.write_text(f'''import {{decode}} from "{ROOT}/src/zx/format.ts";
import {{installReader}} from "{ROOT}/src/zx/reader.ts";
import reader from "{reader}";
import {{Runtime}} from "{ROOT}/src/platform/web/runtime.ts";
import fs from "node:fs";
import path from "node:path";
import assert from "node:assert/strict";
import {{spawnSync}} from "node:child_process";
installReader(reader);
const directory=path.resolve(process.argv[2]);
const manifest={json.dumps(manifest)};
for(const test of manifest) {{
  const image=path.join(directory,test.name+".zx");
  const program=decode(fs.readFileSync(image));
  const modules=program.modules.map(module=>program.strings[module.id]);
  assert.equal(modules.filter(id=>id===test.adapter).length,test.math,test.name+" Math dependency");
  if(!test.run) continue;
  for(const [backend,command,args] of [
    ["core",path.join(directory,"zx-core"),[image]],
    ["native",path.join(directory,test.name+"-native"),[]]
  ]) {{
    const result=spawnSync(command,args,{{encoding:"utf8",timeout:60000}});
    assert.equal(result.status,0,test.name+" "+backend+": "+result.stderr);
    assert.equal(result.stdout.trim(),"43",test.name+" "+backend);
  }}
  const output=[];
  const runtime=new Runtime(program,{{write(text){{output.push(text)}}}});
  await runtime.start();
  assert.equal(output.join("\\n").trim(),"43",test.name+" Node");
}}
console.log("PASS Math binding-selected linkage: "+manifest.length+" images; core/native/Node lexical, namespace, cross-module/cycle and headless cases; web dependency checks");
''')
        bundle = work / 'driver.mjs'
        run('node_modules/.bin/esbuild', driver, '--bundle', '--platform=node',
            '--format=esm', '--target=node22', '--loader:.wasm=binary',
            '--outfile=' + str(bundle), env=env)
        if artifacts:
            print('Prepared Math linkage execution artifacts: ' + str(work))
            return
        (work / 'zx-core').symlink_to(ROOT / 'build/zx-core')
        print(run('node', bundle, work, env=env).strip())
        for name in ('webplain', 'webmath'):
            print(run('node', 'tests/zx-image/js_math_browser.mjs', work,
                      name, env=env).strip())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare', type=Path, help='build artifacts without executing them')
    main(parser.parse_args().prepare)
