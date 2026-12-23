#!/usr/bin/env python3
"""What a program sees of `arguments`, interpreted, native and in a page. The text is Node's."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'tests/compiler/arguments_object.mjs'
EXPECTED = SOURCE.with_suffix('.txt')
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}


def run(*command):
    result = subprocess.run([str(c) for c in command], cwd=ROOT, env=ENV, text=True,
                            capture_output=True, timeout=300)
    assert result.returncode == 0, (command, result.stderr[-1500:])
    return result.stdout


def build(output, *options):
    run(ROOT / 'build/ziran-compile', 'build', SOURCE, *options, '-o', output)


def main():
    with tempfile.TemporaryDirectory(prefix='zx-arguments-') as folder:
        work = Path(folder).resolve()
        build(work / 'a.zx')
        assert run(ROOT / 'build/ziran-run', work / 'a.zx') == EXPECTED.read_text()
        build(work / 'a', '--target', 'native')
        assert run(work / 'a') == EXPECTED.read_text()
        page = work / 'arguments'
        page.mkdir()
        build(page / 'client', '--target', 'web')
        shutil.move(page / 'client.html', page / 'index.html')
        shutil.copy(page / 'index.html', page / 'client.html')
        shutil.copy(EXPECTED, work / 'arguments.txt')
        run('node', ROOT / 'tests/zx-image/web_browser.mjs', work, 'arguments')
    print('arguments object PASS')


if __name__ == '__main__':
    main()
