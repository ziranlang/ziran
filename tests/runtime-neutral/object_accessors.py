#!/usr/bin/env python3
"""Node differential for explicit accessor policy on saved ZX images."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / 'build'


def run(*args):
    done = subprocess.run([str(arg) for arg in args], cwd=ROOT, capture_output=True,
                          text=True, timeout=180)
    assert done.returncode == 0, f'{args}:\n{done.stdout[-4000:]}\n{done.stderr[-4000:]}'
    return done.stdout


def inventory(image):
    return json.loads(run(BUILD / 'ziran-compile', 'inspect', image, '--details'))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--simple-baseline', type=Path, required=True)
    args = parser.parse_args()
    baseline = args.simple_baseline.read_bytes()
    simple = BUILD / 'runtime-simple.zx'
    run(BUILD / 'ziran-compile', 'build', ROOT / 'examples/greetings/main.ts', '-o', simple)
    assert simple.read_bytes() == baseline, 'Unrelated simple image changed'
    assert not [m for m in inventory(simple)['modules']
                if '/javascript/object.c' in m['id']]

    with tempfile.TemporaryDirectory(prefix='object-accessors-') as temporary:
        reader = Path(temporary) / 'reader.mts'
        reader.write_text(
            f'import {{decode}} from "{ROOT}/src/zx/format.ts";\n'
            f'import {{Runtime}} from "{ROOT}/src/platform/web/runtime.ts";\n'
            'import fs from "node:fs";\n'
            'const runtime = new Runtime(decode(fs.readFileSync(process.argv[2])));\n'
            'await runtime.start();\n')
        sources = {name: ROOT / 'tests/runtime-neutral' / (name + '.js')
                   for name in ('object-accessors', 'object-accessors-simple')}
        selections = {
            'membership': 'const value={x:"__defineGetter__" in {}};',
            'destructure': 'const {__lookupGetter__:f}={};const value={x:typeof f};',
            'assignment': 'let f;({__lookupSetter__:f}={}); const value={x:typeof f};',
            'reflect': 'const value={x:typeof Reflect.get({},"__defineGetter__")};',
            'direct': 'const value={}; value.__defineGetter__("x",()=>9);',
            'literal': 'const value={}; const method=value["__defineGetter__"]; method.call(value,"x",()=>9);',
            'computed': 'const value={}; const suffix="Getter__"; const method=value["__define"+suffix]; method.call(value,"x",()=>9);'
        }
        for selection, body in selections.items():
            name = 'object-accessors-' + selection
            source = Path(temporary) / (name + '.js')
            source.write_text('export function main(){' + body + 'console.log(value.x);}\n')
            sources[name] = source
        for name, source in sources.items():
            expected = run('node', '-e', f'import("{source}").then(m=>m.main())')
            image = BUILD / (name + '.zx')
            run(BUILD / 'ziran-compile', 'build', source, '-o', image)
            assert len([m for m in inventory(image)['modules']
                        if '/javascript/object.c' in m['id']]) == 1
            for label, command in {
                'native core': (BUILD / 'zx-core', image),
                'web reader': ('node', '--experimental-transform-types', reader, image)
            }.items():
                actual = run(*command)
                assert actual == expected, f'{name}: {label}\nExpected: {expected}\nActual: {actual}'
            print('PASS:', name, 'Node/native core/web saved-image differential', flush=True)

    runtime = (ROOT / 'zx-runtime/src/zx/reflection.h').read_text()
    for name in ('__defineGetter__', '__defineSetter__', '__lookupGetter__', '__lookupSetter__'):
        assert name not in runtime, 'Accessor dispatch still lives in the runtime'
    print('PASS: unrelated simple image unchanged:', len(baseline), 'bytes, sha256',
          hashlib.sha256(baseline).hexdigest())


if __name__ == '__main__':
    main()
