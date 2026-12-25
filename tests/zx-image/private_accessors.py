#!/usr/bin/env python3
"""Compare private accessor reads, writes and evaluation order with Node."""
from pathlib import Path
from tempfile import TemporaryDirectory

from js_json_adapter import run


def main():
    source = Path(__file__).with_suffix('.js').resolve()
    expected = run('node', str(source))
    with TemporaryDirectory() as folder:
        image = Path(folder, 'private-accessors.zx')
        native = Path(folder, 'private-accessors')
        run('build/ziran-compile', 'build', str(source), '-o', str(image))
        run('build/ziran-compile', 'build', str(source), '--target', 'native', '-o', str(native))
        for command in (['build/ziran-run', str(image)], [str(native)]):
            actual = run(*command)
            if actual != expected:
                raise AssertionError((command[0], actual, expected))
    print('PASS private accessors match Node, interpreted and native')


if __name__ == '__main__':
    main()
