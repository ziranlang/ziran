#!/usr/bin/env python3
"""Letters, codes, comparisons, templates and numbers of texts give what Node gives, native and
interpreted, also after a program replaced or removed methods of String.prototype.
The .txt files hold the output of Node."""
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = Path(__file__).with_suffix('')


def run(*command: object) -> str:
    return subprocess.run([str(part) for part in command], cwd=ROOT, check=True, timeout=300,
                          capture_output=True, text=True).stdout


with tempfile.TemporaryDirectory(prefix='text-reads-') as temp:
    for source in ('reads.ts', 'numbers.ts', 'appends.ts', 'codes.js', 'replaced.js',
                   'tables.js', 'parts.js', 'in_place.js', 'searches.js',
                   'templates.js'):
        program = PROGRAMS / source
        expected = program.with_suffix('.txt').read_text()
        assert run(ROOT / 'build/ziran-compile', 'run', program) == expected, f'{source}, native'
        image = Path(temp) / f'{program.stem}.zx'
        run(ROOT / 'build/ziran-compile', 'build', program, '-o', image)
        assert run(ROOT / 'build/ziran-run', image) == expected, f'{source}, interpreted'
print('PASS letters, codes, comparisons and templates as in Node, also with replaced methods')
