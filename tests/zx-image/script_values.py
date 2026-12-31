#!/usr/bin/env python3
"""Compare the values of evaluated scripts with Node's: interpreted and on the web."""
from js_json_adapter import ROOT, run
from symbol_statics import DRIVER

# The scripts share the global scope of a worker, which has no document.
START = 'await new Runtime(program, { write }).start();'
SCOPE = '''globalThis.self = globalThis;
const runtime = new Runtime(program, { write });
runtime.documentLookup = () => null;
await runtime.start();'''
assert START in DRIVER


def main():
    source, base = 'tests/zx-image/script_values.js', ROOT / 'build/script-values'
    image, bundle = base.with_suffix('.zx'), base.with_suffix('.mjs')
    # A CommonJS file, so that the scripts of Node share one global scope too.
    script = base.with_suffix('.cjs')
    script.write_text((ROOT / source).read_text())
    expected = run('node', str(script))
    run('build/ziran-compile', 'build', source, '-o', str(image))
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
        '--target=es2022', '--loader:.wasm=binary', '--outfile=' + str(bundle),
        input=DRIVER.replace(START, SCOPE).replace('IMAGE', repr(str(image))))
    for command in (['build/ziran-run', str(image)], ['node', str(bundle)]):
        output = run(*command)
        if output != expected:
            raise AssertionError((command[0], output, expected))
    print('PASS values of evaluated scripts, interpreted and web')


if __name__ == '__main__':
    main()
