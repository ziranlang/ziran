"""Random edits of a view, against one built from scratch at every step, and a
long run of rebuilds that must not need more memory. Needs Xvfb."""
import os
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SANITIZE = '-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined'


def main():
    env = {**os.environ, 'ZIRAN_ROOT': str(ROOT), 'ASAN_OPTIONS': 'detect_leaks=0'}
    env.pop('DISPLAY', None)
    env.pop('WAYLAND_DISPLAY', None)
    with tempfile.TemporaryDirectory(prefix='ziran-random-tree-') as folder:
        image, reference = f'{folder}/tree.zx', f'{folder}/reference'
        subprocess.run(['build/ziran-compile', 'build', 'tests/ui/random_tree.tsx',
                        '-o', image], cwd=ROOT, env=env, check=True)

        # Few rows, so that only a leak can make the memory grow.
        source = (ROOT / 'tests/ui/random_tree.tsx').read_text()
        for large, small in (('700', '30'), ('% 5) * 150', '% 5) * 4'),
                             ('i < 30', 'i < 6'), ('rows.length < 60', 'rows.length < 9')):
            assert large in source, large
            source = source.replace(large, small)
        few = f'{folder}/few'
        Path(few + '.tsx').write_text(source)
        subprocess.run([str(ROOT / 'build/ziran-compile'), 'build', few + '.tsx', '-o',
                        few + '.zx'], cwd=ROOT, env=env, check=True)

        sliding = f'{folder}/sliding.zx'
        subprocess.run(['build/ziran-compile', 'build', 'tests/ui/sliding_rows.tsx',
                        '-o', sliding], cwd=ROOT, env=env, check=True)

        def run(name, flags, *modes):
            subprocess.run(['make', '-s', '-f', 'tests/ui/random_tree.mk',
                            f'RANDOM_TREE={folder}/{name}',
                            f'RANDOM_TREE_FLAGS={flags}', f'{folder}/{name}'],
                           cwd=ROOT, env=env, check=True)
            costs, rows = [], []
            for mode in ('record', 'compare'):
                output = subprocess.run(
                    [ROOT / 'tools/private-display', f'{folder}/{name}', sliding,
                     reference, mode, '128'], cwd=ROOT, env=env, check=True,
                    timeout=120, stdout=subprocess.PIPE, text=True).stdout
                print('sliding rows:', output, end='')
                costs.append(int(re.search(r'(\d+) styles computed', output)[1]))
                rows.append(int(re.search(r'(\d+) flex rows laid out', output)[1]))
            # Four new rows per shift, plus initial layout and theme changes.
            # Recomputing all 32 for every shift costs over 1,000 row layouts.
            assert 0 < rows[1] * 10 < rows[0], rows
            # A positional-only restore cascades over every row on each shift.
            assert costs[1] * 12 < costs[0], costs
            for mode, steps in modes:
                output = subprocess.run(
                    [ROOT / 'tools/private-display', f'{folder}/{name}',
                     few + '.zx' if mode == 'loop' else image, reference, mode,
                     str(steps)], cwd=ROOT, env=env, check=True, timeout=280,
                    stdout=subprocess.PIPE, text=True).stdout
                print(output, end='')
            return output

        run('sanitized', SANITIZE, ('record', 400), ('compare', 400))
        loop = run('plain', '', ('record', 800), ('compare', 800), ('loop', 40000))
        early, late = map(int, re.findall(r': (\d+) KiB', loop))
        assert late < early * 1.05, (early, late)
    print('PASS random tree: children, layout, clicks, accessibility, memory')


if __name__ == '__main__':
    main()
