"""Publish verified ZX04 follow-up runs separately from the full Linux corpus."""
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / 'site/assets'
SUITES = ROOT / 'plans/zx04/suites'


def build():
    index = json.loads((SUITES / 'run-status.json').read_text())['suites']
    full = (ASSETS / 'cleverwasm-benchmarks-linux.json').read_bytes()
    baseline = json.loads(full)
    if baseline['ziran']['format'] != 'ZX04' or len(baseline['workloads']) != 162:
        raise ValueError('Expected the complete ZX04 Linux report')
    reports = {'full_sha256': hashlib.sha256(full).hexdigest()}
    for key in ('views', 'core', 'integer', 'polybench', 'float-calls'):
        entry = index['wasm-' + key]
        raw = (ROOT / entry['report']).read_bytes()
        if hashlib.sha256(raw).hexdigest() != entry['sha256']:
            raise ValueError(f'Unverified {key} results')
        data = json.loads(raw)
        for field in ('cpu', 'affinity', 'host_sha256', 'clever', 'corpus', 'pairs', 'warmups', 'samples'):
            if data[field] != baseline[field]:
                raise ValueError(f'{key} changed {field}')
        reports[key] = data
    path = ASSETS / 'cleverwasm-followups.json'
    path.write_text(json.dumps(reports, separators=(',', ':')) + '\n')


if __name__ == '__main__':
    build()
