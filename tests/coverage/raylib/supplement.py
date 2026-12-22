"""Compare composed text, trace callbacks and explicit browser limits outside the score."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

from reference import extract

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def compare(work):
    env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0')
    for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(name, None)

    def run(*command):
        return subprocess.check_output(command, cwd=ROOT, env=env, timeout=300)

    def check(name, expected, *command):
        actual = run(*command)
        if actual != expected:
            raise RuntimeError(f'{name}: expected {expected!r}, got {actual!r}')
        print(name, 'passed')

    def browser(stem, image, expected):
        entry = work / stem
        run('./ziran', 'build', image, '--target', 'web', '-o', entry)
        if image.read_bytes() != (work / f'{stem}-web.zx').read_bytes():
            raise RuntimeError('Web package changed the ZX image')
        features = work / f'{stem}.json'
        features.write_text(json.dumps([line.split()[0] for line in expected.decode().splitlines()]))
        check(stem, expected, 'node', HERE / 'browser.ts', ROOT, entry, features)

    extract(work)
    reference = work / 'reference'
    run('cc', '-std=c99', '-O2', '-DRAYLIB_REFERENCE', '-I', work, HERE / 'extensions.c',
        work / 'libraylib.a', '-lX11', '-lm', '-ldl', '-pthread', '-o', reference)
    expected = run(ROOT / 'tools/private-display', reference)
    image = work / 'extra.zx'
    native = work / 'native'
    run('./ziran', 'build', HERE / 'extensions.c', '--target', 'zx', '-o', image)
    check('ZX', expected, './ziran', 'run', image)
    check('Portable', expected, 'node', HERE.parent / 'portable.ts', image)
    browser('composed', image, expected)
    run('./ziran', 'build', image, '--target', 'native', '-o', native)
    check('Native', expected, native)
    limits = work / 'limits.zx'
    run('./ziran', 'build', HERE / 'web-limits.c', '--target', 'zx', '-o', limits)
    browser('limits', limits, b'denied 1 1 1\nunavailable 1 0 0 0\ndisconnected 0\n')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as directory:
        compare(Path(directory))
