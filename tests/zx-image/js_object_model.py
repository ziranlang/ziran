#!/usr/bin/env python3
"""Compare the portable Reflect and Proxy adapters with Node on core, native and web ZX."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
FAMILIES = {
    'reflect': ('Reflect', [*range(157, 169), 170]),
    'proxy': ('Proxy', [171, 172]),
}


def run(*args, **kwargs):
    result = subprocess.run([str(a) for a in args], cwd=ROOT, text=True,
                            capture_output=True, **kwargs)
    if result.returncode:
        error = '\n'.join(line[:400] for line in result.stderr.splitlines()[-20:])
        raise RuntimeError(f'{args}: {error}')
    return result.stdout


def compare(name, actual, expected):
    if actual != expected:
        a, e = actual.splitlines(), expected.splitlines()
        differences = [(i + 1, x, y) for i, (x, y) in enumerate(zip(a, e)) if x != y]
        raise AssertionError((name, len(a), len(e), differences[:8]))


def check(family, work, env):
    name, retired = FAMILIES[family]
    expected = run('node', '--input-type=module', '--eval',
                   f'import {{cases}} from "./tests/zx-image/js_{family}_cases.mjs";'
                   f'cases({name}, console.log);')
    image = work / f'{family}.zx'
    run('build/ziran-compile', 'build', f'tests/zx-image/js_{family}.mjs', '-o', image, env=env)
    run('build/ziran-compile', 'build', image, '--target', 'native', '-o',
        work / f'{family}-native', env=env)
    compare(f'core {name}', run('build/zx-core', image, env=env), expected)
    compare(f'native {name}', run(work / f'{family}-native', env=env), expected)
    driver = f'''
import fs from "node:fs";
import {{decode}} from "./src/zx/format.ts";
import {{installReader}} from "./src/zx/reader.ts";
import reader from "./build/zx-reader.wasm";
import {{Runtime}} from "./src/platform/web/runtime.ts";
installReader(reader);
const program = decode(fs.readFileSync({str(image)!r}));
const adapters = program.modules.filter((m) =>
  program.strings[m.id].endsWith("javascript/{family}.c"));
if (adapters.length !== 1) throw Error("expected one {name} adapter");
const output = [];
const runtime = new Runtime(program, {{write(text) {{ output.push(text + "\\n"); }}}});
for (const id of {retired!r}) {{
  let rejected = false;
  try {{ runtime.builtin(id); }} catch (error) {{ rejected = /invalid builtin/.test(String(error)); }}
  if (!rejected) throw Error("retired {name} builtin accepted: " + id);
}}
await runtime.start();
process.stdout.write(output.join(""));
'''
    bundle = work / f'{family}-driver.mjs'
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
        '--target=es2022', '--loader:.wasm=binary', f'--sourcefile=js-{family}-driver.ts',
        '--outfile=' + str(bundle), input=driver)
    compare(f'web {name}', run('node', bundle), expected)
    return len(expected.splitlines()), len(retired)


def main():
    with tempfile.TemporaryDirectory(prefix='zx-object-model-') as directory:
        work = Path(directory)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), TMPDIR=str(work))
        for family in FAMILIES:
            lines, retired = check(family, work, env)
            print(f'{FAMILIES[family][0]} adapter: {lines} matching lines on core, native '
                  f'and web; {retired} retired builtins rejected')


if __name__ == '__main__':
    main()
