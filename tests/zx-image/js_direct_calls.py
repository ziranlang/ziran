#!/usr/bin/env python3
"""Direct Math and Reflect calls equal the ordinary methods on every host."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'


def run(*args, env):
    done = subprocess.run([str(a) for a in args], cwd=ROOT, env=env,
                          capture_output=True, text=True, timeout=300)
    if done.returncode:
        sys.exit(f"{' '.join(map(str, args))}\n{done.stdout}{done.stderr}")
    return done.stdout


def main():
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache'))
    scratch = cache / 'ziran/tests/direct-calls'
    scratch.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), HARMONY_DESKTOP_RECOVERY='0')
    for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(name, None)
    print(run('node', '--experimental-transform-types',
              'tests/zx-image/web_typed_operations.ts', 'build/zx-reader.wasm',
              env=env).strip())
    for name in ('math', 'reflect'):
        source = ROOT / f'tests/zx-image/js_{name}_direct.ts'
        with tempfile.TemporaryDirectory(dir=scratch) as directory:
            work = Path(directory)
            run(COMPILER, 'build', source, '-o', work / 'app.zx', env=env)
            run(COMPILER, 'build', source, '--target', 'native', '-o', work / 'app', env=env)
            run(COMPILER, 'build', source, '--target', 'web', '-o', work / 'web/client', env=env)
            results = {
                'interpreter': run(ROOT / 'build/ziran-run', work / 'app.zx', env=env),
                'native': run(work / 'app', env=env),
                'Chromium': run('node', 'tests/zx-image/js_direct_browser.mjs',
                                work, 'web', env=env),
            }
            for host, output in results.items():
                assert 'PASS' in output, (name, host, output)
        print(f'PASS direct {name} calls: {", ".join(results)}')


if __name__ == '__main__':
    main()
