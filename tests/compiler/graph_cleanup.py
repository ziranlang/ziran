"""Shared final graph pass: structural oracle and three frontend consumers.

Run after make -j1 build/ziran-compile build/ziran-run runner-core runner-portable.
Also build spec/zx-spec/build/zx01-check from its owning Makefile.
Artifacts use the SDK's normal build directory.
"""
import json
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def run(*args):
    result = subprocess.run([str(a) for a in args], cwd=ROOT,
                            capture_output=True, text=True, timeout=300)
    assert result.returncode == 0, (args, result.stdout[-4000:], result.stderr[-4000:])
    return result.stdout


def main():
    run(os.environ.get('CC', 'cc'), '-std=gnu11', '-O1', '-ffunction-sections',
        '-fdata-sections', '-Isrc', 'tests/compiler/graph_cleanup.c',
        '-Wl,--gc-sections', '-lm', '-o', 'build/graph-cleanup')
    print(run('build/graph-cleanup').strip())
    for suffix, source in [('ts', 'graph_cleanup.ts'), ('c', 'graph_cleanup_guest.c'),
                           ('lua', 'graph_cleanup.lua')]:
        image = ROOT / f'build/graph-cleanup-{suffix}.zx'
        run('build/ziran-compile', 'encode', ROOT / 'tests/compiler' / source, '-o', image)
        graph = json.loads(run('build/ziran-compile', 'inspect', image, '--graph'))['graph']
        assert isinstance(graph['functions'], list) and graph['functions']
        run('spec/zx-spec/build/zx01-check', image)
        if suffix == 'ts':
            result = run('build/ziran-run', '--call', 'probe', '[]', image)
            assert result.strip().endswith('45'), result
        elif suffix == 'c':
            run('build/zx-core', image)
        else:
            result = run('build/ziran-run', image)
            assert result.strip() == '3', result
        print(f'PASS {suffix}: branches, loop-carried values and effects; scanner and SDK reader')


if __name__ == '__main__':
    main()
