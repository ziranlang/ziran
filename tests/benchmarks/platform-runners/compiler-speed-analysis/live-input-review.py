"""Validate the accepted classifier capture and exercise its archived production code."""
import gzip
import hashlib
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent


def main():
    capture = json.loads(gzip.decompress((HERE / 'live-input-breeze.json.gz').read_bytes()))
    assert capture['valid'] and not capture['changed']
    rows = capture['rows']
    assert len(rows) == 12 and len({r['sha256'] for r in rows}) == 1
    assert {(r['pair'], r['mode']) for r in rows} == {(p, m) for p in [-1, 0, 1, 2, 3, 4] for m in ['scalar', 'parallel']}
    assert all(r['case'] == 'breeze' for r in rows)
    for row in rows:
        if 'profile' in row:
            report = row['profile']
            assert row['pair'] in [-1, 4] and not report['incomplete'] and not report['abandoned_scopes']
            assert sum(r['self_ns'] for r in report['records']) + report['unscoped_ns'] == report['elapsed_ns']
    for arm in ['scalar', 'parallel']:
        timed = [r for r in rows if r['mode'] == arm and 'profile' not in r]
        assert len(timed) == 4
        print(arm, 'wall/CPU ms, RSS MiB', *(round(median(r[key] for r in timed), 3) for key in ['ms', 'cpu_ms']),
              round(median(r['rss_kib'] for r in timed) / 1024, 3))
    patch = (HERE / 'live-input-production.patch').read_text()
    header = patch.split('+++ b/codegen/block_inputs.h\n', 1)[1]
    header = ''.join(line[1:] for line in header.splitlines(True) if line.startswith('+'))
    assert hashlib.sha256(header.encode()).hexdigest() == capture['files']['src/compiler/codegen/block_inputs.h']
    source = (HERE / 'live-input-production-oracle.c').read_text().replace(
        '#include "../../../../src/compiler/codegen/block_inputs.h"', header)
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as folder:
        binary = Path(folder) / 'oracle'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-x', 'c', '-', '-o', binary],
                       input=source.encode(), check=True)
        subprocess.run([binary], check=True, timeout=60)
    for name, count in [('live-input-pairs.rejected.json.gz', 23), ('live-input-practice.rejected.json.gz', 11)]:
        rejected = json.loads(gzip.decompress((HERE / name).read_bytes()))
        assert not rejected['valid'] and len(rejected['rows']) == count
    print('Accepted rows, complete profile accounting, exact archived header and rejected exclusions verified')


if __name__ == '__main__':
    main()
