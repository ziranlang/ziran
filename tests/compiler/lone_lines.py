#!/usr/bin/env python3
"""Each line of lone_lines/cases.txt is a program of its own that prints what Node prints.
A line that starts with "ts: " is TypeScript.

An image has the methods and shared parents of its values only where its code can ask for
them. Larger tests name so much that nothing is ever missing."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CASES = Path(__file__).with_suffix('') / 'cases.txt'


def run(*command):
    done = subprocess.run([str(c) for c in command], cwd=ROOT, text=True, capture_output=True,
                          timeout=300, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    return done.stdout + (f'[{done.returncode}] {done.stderr}' if done.returncode else '')


def check(case):
    path, line = case
    path.write_text(line + '\nexport {};\n')
    expected = run('node', '--no-warnings', '--experimental-strip-types', path)
    image = path.with_suffix('.zx')
    built = run(ROOT / 'build/ziran-compile', 'build', path, '-o', image)
    found = run(ROOT / 'build/ziran-run', image) if image.exists() else built
    return None if found == expected else f'{line}\n  {found!r}, not {expected!r}'


def main():
    lines = CASES.read_text().splitlines()
    with tempfile.TemporaryDirectory(prefix='lone-') as temp, ThreadPoolExecutor(4) as pool:
        cases = [(Path(temp) / f'{i}.{"ts" if line.startswith("ts: ") else "mjs"}',
                  line.removeprefix('ts: ')) for i, line in enumerate(lines)]
        wrong = [text for text in pool.map(check, cases) if text]
    assert not wrong, '\n'.join(wrong) + f'\n{len(wrong)} of {len(lines)} differ'
    print(f'lone lines: PASS {len(lines)}')


if __name__ == '__main__':
    main()
