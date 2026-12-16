"""Bind the current measurements and historical subsets to their verified inputs."""
import hashlib
import json
from pathlib import Path
import runpy

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / 'site/assets'
SUITES = ROOT / 'plans/zx04/suites'


def build():
    index = json.loads((SUITES / 'run-status.json').read_text())['suites']

    def verified(key):
        entry = index[key]
        raw = (ROOT / entry['report']).read_bytes()
        if hashlib.sha256(raw).hexdigest() != entry['sha256']:
            raise ValueError(f'Unverified {key} results')
        return json.loads(raw)

    baseline = verified('cleverwasm')
    current = verified('cleverwasm-recheck')
    compare = runpy.run_path(str(ROOT / 'tests/benchmarks/cleverwasm/compare.py'))['compare']
    compare(baseline, current, baseline=index['cleverwasm']['sha256'])
    reports = {'full_sha256': index['cleverwasm-recheck']['sha256'], 'baseline': baseline}
    for key in ('views', 'core', 'integer', 'polybench', 'float-calls'):
        data = verified('wasm-' + key)
        for field in ('cpu', 'affinity', 'host_sha256', 'clever', 'corpus', 'pairs', 'warmups', 'samples'):
            if data[field] != baseline[field]:
                raise ValueError(f'{key} changed {field}')
        reports[key] = data
    path = ASSETS / 'cleverwasm-followups.json'
    path.write_text(json.dumps(reports, separators=(',', ':')) + '\n')


if __name__ == '__main__':
    build()
