"""Exercise production register joins and compare counter proofs with 22dd0fa."""
import hashlib
import json
import os
import re
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
BASE = '22dd0faa5830ba7fad898deff71ebd713dc6a0b9'
HEADER = 'codegen/value_flow.h'


def main():
    original = subprocess.check_output(['git', '-C', ROOT / 'src/compiler', 'show', BASE + ':' + HEADER])
    reference = json.loads((HERE / 'encode-historical.json').read_text())['compiler_source_sha256']
    assert hashlib.sha256(original).hexdigest() == reference[BASE][HEADER]
    # The current solver indexes a compact column map. Keep the historical
    # solver's original transfer functions and state layout together.
    body = original[original.index(b'#define COUNTER_INFINITY'):original.rindex(b'#endif')]
    solver = re.sub(rb'\b(counter_\w+|CounterRange|CounterFlow|COUNTER_\w+)\b',
                    rb'original_\1', body)
    test = (HERE / 'encode-differential.c').read_bytes().replace(b'/* BASELINE_SOLVER */', solver)
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as tmp:
        for name, flags in [('scalar', ['-U__SSE2__']), ('sse2', ['-msse2', '-DTEST_SSE2'])]:
            binary = Path(tmp) / name
            subprocess.run([os.environ.get('CC', 'cc'), '-std=c99', '-O2', *flags, '-ffunction-sections',
                            '-fdata-sections', '-Wl,--gc-sections', '-Isrc', '-x', 'c', '-', '-lm', '-o', binary],
                           cwd=ROOT, input=test, check=True)
            subprocess.run([binary], check=True, timeout=120)
            print(name, '65536 byte pairs, 12000 control-flow graphs passed')


if __name__ == '__main__':
    main()
