#!/usr/bin/env python3
"""Compare CSS example trees/styles and two real click results across frontends.

This checks the headless native UI adapter, not raster output or pixel equality.
"""
import difflib
import json
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS='1')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(key, None)
    env['HARMONY_DESKTOP_RECOVERY'] = '0'
    subprocess.run(['make', '-j1', '-f', 'tests/ui/image_parity.mk',
                    'build/ui-image-parity', 'build/ziran-compile'], cwd=ROOT, env=env, check=True)
    snapshots = {}
    for extension in ('tsx', 'lua'):
        image = ROOT / 'build' / f'ui-parity-css-{extension}.zx'
        subprocess.run([ROOT / 'build/ziran-compile', 'encode', ROOT / 'examples/css' / f'main.{extension}',
                        '--sdk-from', ROOT, '-o', image], cwd=ROOT, env=env, check=True)
        subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image],
                       cwd=ROOT, env=env, check=True, capture_output=True)
        result = subprocess.check_output([ROOT / 'build/ui-image-parity', image],
                                         cwd=ROOT, env=env, timeout=60)
        states = [json.loads(line) for line in result.splitlines()]
        assert len(states) == 3, states
        for step, state in enumerate(states):
            assert any(node['text'] == f'count: {step}' for node in state['nodes']), state
        snapshots[extension] = json.dumps(states, indent=2, sort_keys=True).splitlines()
    difference = list(difflib.unified_diff(snapshots['tsx'], snapshots['lua'],
                                          fromfile='TSX', tofile='Lua'))
    assert not difference, '\n'.join(difference)
    print('PASS CSS: identical trees and checked styles initially and after two clicks (TSX/Lua)')


if __name__ == '__main__':
    main()
