#!/usr/bin/env python3
"""Exercise a large interpreter operand buffer in the headless Wasm executor."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(*command, env):
    result = subprocess.run(list(map(str, command)), cwd=ROOT, env=env,
                            capture_output=True, text=True, timeout=300)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    return result.stdout


def prepare(work, env, compiler=ROOT / 'build/ziran-compile'):
    assert compiler.is_file(), 'Build the current compiler before this test'
    work.mkdir(parents=True, exist_ok=True)
    (work / 'sequence.c').write_text('''#include <zx.h>
static Value count(Value values) {
  /* Only the C executor has value identities. */
  return zxv_number(zxv_value_id(values) ? zxv_length(values) : 0);
}
static void zx_module_init(void) {
  zxv_export("count", zxv_callback(count));
}
''')
    (work / 'operands.mjs').write_text(
        'import {print} from "ziran";\n'
        'import {count} from "./sequence.c";\n'
        'export function main() {const values=[' + ','.join(['0'] * 5200) +
        ']; print(count(values));}\n')
    image = work / 'operands.zx'
    run(compiler, 'build', work / 'operands.mjs', '-o', image, env=env)
    graph = json.loads(run(compiler, 'inspect', image, '--graph', env=env))
    assert not any('javascript/math' in m['id'] for m in graph['modules'])
    web = work / 'operands'
    if web.exists():
        shutil.rmtree(web)
    web.mkdir()
    run(compiler, 'build', image, '--target', 'web', '-o', web / 'client', env=env)
    assert (web / 'client.wasm').is_file(), 'Control must use the C executor'
    (work / 'operands.txt').write_text('5200\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare', type=Path, help='build artifacts without executing')
    parser.add_argument('--compiler', type=Path, default=ROOT / 'build/ziran-compile')
    args = parser.parse_args()
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    if args.prepare:
        prepare(args.prepare.resolve(), env, args.compiler.resolve())
        print('Prepared headless Wasm operand control:', args.prepare)
        return
    with tempfile.TemporaryDirectory(prefix='ziran-web-stack-') as temporary:
        work = Path(temporary)
        prepare(work, env, args.compiler.resolve())
        # GUI test displays are private; no visible-desktop capture or input.
        for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
            env.pop(key, None)
        env['HARMONY_DESKTOP_RECOVERY'] = '0'
        print(run(ROOT / 'tools/private-display', 'node', ROOT / 'tests/zx-image/web_browser.mjs',
                  work, 'operands', env=env).strip())


if __name__ == '__main__':
    main()
