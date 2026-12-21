#!/usr/bin/env python3
"""Run shared descriptor fixtures through independent C, SDK and browser readers."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'spec/zx-spec/tests'))
from descriptor_fixtures import check, fixtures


def main():
    checker = ROOT / 'spec/zx-spec/build/zx01-check'
    compiler = ROOT / 'build/ziran-compile'
    assert checker.is_file() and (ROOT / 'build/zx-reader.wasm').is_file(), \
        'Build the canonical spec checker and browser reader before this test'
    with tempfile.TemporaryDirectory(prefix='ziran-promise-descriptors-') as temporary:
        work = Path(temporary)
        count = check(checker, work, compiler)
        cases = []
        for index, (name, valid, data) in enumerate(fixtures()):
            file = work / f'{index}.zx'
            file.write_bytes(data)
            cases.append(dict(name=name, valid=valid, file=str(file)))
        manifest = work / 'cases.json'
        manifest.write_text(json.dumps(cases))
        subprocess.run(['node', '--experimental-transform-types',
                        'tests/zx-image/metadata.ts', manifest], cwd=ROOT,
                       env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), check=True, timeout=180)
    print(f'PASS {count} descriptor fixtures: independent C, SDK inspector and browser Wasm reader')


if __name__ == '__main__':
    main()
