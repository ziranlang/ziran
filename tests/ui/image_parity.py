#!/usr/bin/env python3
"""Compare UI trees, styles, semantics and two click-handler calls across frontends.

This checks the headless native UI adapter, not hit testing or raster equality.
"""
import argparse
import difflib
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--example', action='append')
    parser.add_argument('--clicks', type=int, choices=range(3), default=2,
                        help='Compare initial state only with 0, or also call a click handler')
    args = parser.parse_args()
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS='1')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(key, None)
    env['HARMONY_DESKTOP_RECOVERY'] = '0'
    subprocess.run(['make', '-j1', '-f', 'tests/ui/image_parity.mk',
                    'build/ui-image-parity', 'build/ziran-compile'], cwd=ROOT, env=env, check=True)
    for example in args.example or ('css', 'counter', 'accessibility'):
        snapshots = {}
        outputs = {}
        sizes = {}
        for extension in ('tsx', 'jsx', 'c', 'lua'):
            image = ROOT / 'build' / f'ui-parity-{example}-{extension}.zx'
            subprocess.run([ROOT / 'build/ziran-compile', 'encode',
                            ROOT / 'examples' / example / f'main.{extension}',
                            '--sdk-from', ROOT, '-o', image], cwd=ROOT, env=env, check=True)
            subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image],
                           cwd=ROOT, env=env, check=True, capture_output=True)
            with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as directory:
                snapshot = Path(directory) / 'snapshots.jsonl'
                outputs[extension] = subprocess.check_output(
                    [ROOT / 'build/ui-image-parity', image, str(args.clicks), snapshot],
                    cwd=ROOT, env=env, timeout=60)
                states = [json.loads(line) for line in snapshot.read_text().splitlines()]
            assert len(states) == args.clicks + 1, states
            for step, state in enumerate(states):
                if example in ('css', 'counter'):
                    assert any(node['text'] == f'count: {step}' for node in state['nodes']), state
                elif example == 'accessibility':
                    field = next(node for node in state['nodes']
                                 if node['semantics'].get('0') == [0, 'name'])
                    assert field['semantics']['12'] == [1, step % 2], field
                    assert field['semantics']['14'] == [1, 1 - step % 2], field
            snapshots[extension] = json.dumps(states, indent=2, sort_keys=True).splitlines()
            sizes[extension] = image.stat().st_size
        for extension in ('jsx', 'c', 'lua'):
            assert outputs['tsx'] == outputs[extension], (example, extension, outputs)
            difference = list(difflib.unified_diff(snapshots['tsx'], snapshots[extension],
                                                  fromfile='TSX', tofile=extension))
            assert not difference, '\n'.join(difference)
        print(f'PASS {example}: identical trees, semantics and checked styles through {args.clicks} handler calls; '
              + ', '.join(f'{extension} {size}' for extension, size in sizes.items()) + ' bytes', flush=True)


if __name__ == '__main__':
    main()
