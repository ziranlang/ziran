#!/usr/bin/env python3
"""A library behaves the same from its source and from its compiled image:
constructors, statics, overloads, generics, rest parameters and named types,
and the same wrong calls are refused."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CASES = Path(__file__).with_name('package_classes')
COMPILE = ROOT / 'build/ziran-compile'
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}


def run(*command, good=True):
    result = subprocess.run(command, cwd=ROOT, env=ENV, capture_output=True, text=True, timeout=120)
    if good and result.returncode:
        raise SystemExit(f'{command}\n{result.stdout}{result.stderr}')
    return result


def main():
    with tempfile.TemporaryDirectory(prefix='package-classes-') as directory:
        work = Path(directory)
        shutil.copytree(CASES, work, dirs_exist_ok=True)
        run(COMPILE, 'build', work / 'library.ts', '-o', work / 'library.zx')
        output, refusals = [], []
        for target in ('./library', './library.zx'):
            for name in ('client', 'invalid'):
                text = (CASES / f'{name}.ts').read_text().replace('"./library"', f'"{target}"')
                (work / f'{name}.ts').write_text(text)
            run(COMPILE, 'build', work / 'client.ts', '-o', work / 'client.zx')
            output.append(run(ROOT / 'build/ziran-run', work / 'client.zx').stdout)
            result = run(COMPILE, 'check', work / 'invalid.ts', good=False)
            if not result.returncode:
                raise SystemExit(f'{target}: wrong calls were accepted')
            refusals.append(re.findall(r'invalid\.ts:(\d+:\d+)', result.stdout + result.stderr))
        if output[0] != output[1]:
            raise SystemExit(f'source printed\n{output[0]}\nimage printed\n{output[1]}')
        lines = (CASES / 'invalid.ts').read_text().count(';\n') - 2
        if refusals[0] != refusals[1] or len(refusals[0]) != lines:
            raise SystemExit(f'refused calls differ: {refusals}, expected {lines}')
    print(f'PASS a compiled library matches its source and refuses {lines} wrong calls')


if __name__ == '__main__':
    main()
