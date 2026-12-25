#!/usr/bin/env python3
"""Check private method identity, branding and receivers against Node."""
from pathlib import Path
from tempfile import TemporaryDirectory

from js_json_adapter import compare, run


def main():
    fixture = Path(__file__).resolve().with_suffix('.js')
    expected = run('node', fixture)
    with TemporaryDirectory() as folder:
        image = Path(folder, 'private-methods.zx')
        native = Path(folder, 'private-methods')
        run('build/ziran-compile', 'build', fixture, '-o', image)
        compare('interpreted', run('build/ziran-run', image), expected)
        run('build/ziran-compile', 'build', fixture, '--target', 'native', '-o', native)
        compare('native', run(native), expected)
    print('PASS private methods match Node, interpreted and native')


if __name__ == '__main__':
    main()
