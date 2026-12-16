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
    # The archive adds a disjoint selection to the unchanged fixed report.
    # Publish only those new rows as a separate chart, never a blended score.
    expanded = verified('cleverwasm-expanded')
    result = compare(baseline, expanded, baseline=index['cleverwasm']['sha256'])
    extension = expanded['extension']
    indices = extension['added_indices']
    changes = [i for i, (old, new) in enumerate(zip(current['workloads'],
                                                  expanded['workloads'], strict=True))
               if old != new]
    if (extension['fixed_sha256'] != reports['full_sha256']
            or expanded['ziran'] != current['ziran'] or indices != changes
            or len(indices) != index['cleverwasm-expanded']['added']
            or result['lost'] or result['total']['matched'] != current['matched'] + len(indices)):
        raise ValueError('Changed fixed measurements or unexpected additions')
    added = [expanded['workloads'][i] for i in indices]
    if result['gained'] != [row['id'] for row in added]:
        raise ValueError('Expected only new pairs in the additional comparison')
    keys = ('schema', 'cpu', 'affinity', 'host_sha256', 'clever', 'corpus',
            'pairs', 'warmups', 'samples', 'timeout', 'ziran', 'platform', 'system')
    reports['additional'] = {key: expanded[key] for key in keys}
    reports['additional'].update(workloads=added, measured=max(row['measured'] for row in added),
                                 archive_sha256=index['cleverwasm-expanded']['sha256'])
    path = ASSETS / 'cleverwasm-followups.json'
    path.write_text(json.dumps(reports, separators=(',', ':')) + '\n')


if __name__ == '__main__':
    build()
