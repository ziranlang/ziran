#!/usr/bin/env python3
"""Results that TypeScript infers from the flow of a function body, and what it refuses."""
import os
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}
REFUSED = [(8, 2322), (9, 2322), (10, 2322), (11, 2322), (12, 2322), (14, 18048),
           (16, 2322), (18, 2322)]


def compile(name, output):
    return subprocess.run([ROOT / 'build/ziran-compile', 'build', ROOT / 'tests/compiler' / name,
                           '-o', output], cwd=ROOT, env=ENV, text=True, capture_output=True)


def main():
    with tempfile.TemporaryDirectory(prefix='zx-results-') as folder:
        image = Path(folder) / 'a.zx'
        result = compile('inferred_results.ts', image)
        assert result.returncode == 0, result.stderr[-1500:]
        output = subprocess.run([ROOT / 'build/ziran-run', image], env=ENV, text=True,
                                capture_output=True, check=True).stdout
        assert output == '1\n1 1 null 2.0 1 true 1\n1 undefined true\n', output
        result = compile('inferred_results_refused.ts', image)
        found = [(int(line), int(code))
                 for line, code in re.findall(r':(\d+):\d+: TS(\d+)', result.stderr)]
        assert result.returncode and found == REFUSED, found
    print('inferred results PASS')


if __name__ == '__main__':
    main()
