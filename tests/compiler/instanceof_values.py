#!/usr/bin/env python3
"""Check untyped constructors with instanceof, new and extends, and untyped global names."""
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXPECTED = {
    'instanceof_values.ts': 'true false true true true true true false true true true',
    'untyped_new.ts': '3 4 true true 2 true',
    'class_expressions.js': '1 true true',
    'global_names.js': '2 2,3 undefined',
}


def main():
    for name, expected in EXPECTED.items():
        output = subprocess.run(
            [ROOT / 'build/ziran-compile', 'run', f'tests/compiler/{name}'],
            cwd=ROOT, check=True, capture_output=True, text=True).stdout
        if output.split() != expected.split():
            raise AssertionError(f'{name}: {output}')
    print('PASS untyped constructors and global names')


if __name__ == '__main__':
    main()
