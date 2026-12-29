"""Shared final graph pass: structural oracle and three frontend consumers.

Run after make -j1 build/ziran-compile build/ziran-run runner-core runner-portable.
Also build spec/zx-spec/build/zx01-check from its owning Makefile.
Artifacts use the SDK's normal build directory.
"""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
# FTLC needs the portable runtime sources instead of the system compiler's archive.
PORTABLE = [path for path in (ROOT / 'zx-runtime/portable.mk').read_text().split()
            if path.endswith('.c')]


def inspect_boundaries():
    sys.path.insert(0, str(ROOT / 'spec/zx-spec/tests'))
    from metadata_fixtures import fixtures
    checked = 0
    with tempfile.TemporaryDirectory() as directory:
        image = Path(directory) / 'metadata.zx'
        for name, valid, data in fixtures():
            if not name.startswith(('parameter-count-', 'operation-count-')):
                continue
            assert valid
            image.write_bytes(data)
            graph = json.loads(run('build/ziran-compile', 'inspect', image, '--graph'))['graph']
            count = int(name.rsplit('-', 1)[1])
            block = graph['functions'][-1]['blocks'][0]
            if name.startswith('parameter-count-'):
                assert [p['id'] for p in block['parameters']] == list(range(count))
                assert all(p['type'] == 'i32' for p in block['parameters'])
            else:
                assert len(block['instructions']) == count
                assert [op['result'] for op in block['instructions'][:-1]] == list(range(count - 1))
            checked += 1
    assert checked == 8
    print('PASS compact metadata inspector boundaries: 127, 128, 255, 256 parameters and instructions')


def run(*args):
    result = subprocess.run([str(a) for a in args], cwd=ROOT,
                            capture_output=True, text=True, timeout=300)
    assert result.returncode == 0, (args, result.stdout[-4000:], result.stderr[-4000:])
    return result.stdout


def main():
    inspect_boundaries()
    run('make', '-s', '-j1', '-C', 'zx-runtime', 'SPEC=../spec/zx-spec', 'build/libzx.a')
    run(ROOT / 'tests/standalone-cc', '-std=gnu11', '-O1', '-ffunction-sections',
        '-fdata-sections', '-Isrc', 'tests/compiler/graph_cleanup.c',
        '-DZX_PORTABLE', 'src/zx/context.c', *PORTABLE,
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
            assert json.loads(result.splitlines()[-1]) == 45, result
        elif suffix == 'c':
            run('build/zx-core', image)
        else:
            result = run('build/ziran-run', image)
            assert result.strip() == '3', result
        print(f'PASS {suffix}: branches, loop-carried values and effects; scanner and SDK reader')


if __name__ == '__main__':
    main()
