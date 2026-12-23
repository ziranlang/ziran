#!/usr/bin/env python3
"""Functions and generators, interpreted, native and in a page. The texts are Node's."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
NAMES = ('arguments_object.mjs', 'new_target.mjs', 'generator_scopes.mjs',
         'generator_turns.ts', 'conditional_templates.ts')
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}


def run(*command):
    result = subprocess.run([str(c) for c in command], cwd=ROOT, env=ENV, text=True,
                            capture_output=True, timeout=300)
    assert result.returncode == 0, (command, result.stderr[-1500:])
    return result.stdout


def check(names, native=True):
    with tempfile.TemporaryDirectory(prefix='zx-functions-') as folder:
        work = Path(folder).resolve()
        for name in names:
            source = ROOT / 'tests/compiler' / name
            expected = source.with_suffix('.txt')
            compile = [ROOT / 'build/ziran-compile', 'build', source, '-o']
            run(*compile, work / 'a.zx')
            assert run(ROOT / 'build/ziran-run', work / 'a.zx') == expected.read_text(), name
            if native:
                run(*compile, work / 'a', '--target', 'native')
                assert run(work / 'a') == expected.read_text(), name
            page = work / source.stem.replace('_', '')
            page.mkdir()
            run(*compile, page / 'client', '--target', 'web')
            shutil.move(page / 'client.html', page / 'index.html')
            shutil.copy(page / 'index.html', page / 'client.html')
            shutil.copy(expected, page.with_suffix('.txt'))
            run('node', ROOT / 'tests/zx-image/web_browser.mjs', work, page.name)


def main():
    check(NAMES)
    print('JavaScript functions PASS')


if __name__ == '__main__':
    main()
