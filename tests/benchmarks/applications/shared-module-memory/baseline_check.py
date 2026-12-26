"""Audit the persisted ledger without launching either application."""
from collections import Counter, defaultdict
import gzip
import json
from statistics import median
from baseline import OUT
from baseline_proc import FIELDS


def audit():
    runs = {r['run']: r for r in map(json.loads, (OUT/'runs.jsonl').open())}
    inputs = json.loads((OUT/'pilot-inputs.json').read_text())['binaries']
    totals = defaultdict(Counter)
    counts = defaultdict(list)
    identities = set()
    current = None
    idle = defaultdict(lambda: defaultdict(set))

    def reconcile():
        if current is not None:
            for k in FIELDS:
                residual = current[k] - sums[k]
                assert residual == current['residual'][k]
                rounding = current['vmas'] if k in ('Pss', 'SwapPss') else 0
                assert abs(residual) <= current['jitter'][k] + rounding

    with gzip.open(OUT/'ledger.jsonl.gz', 'rt') as stream:
        for line in stream:
            row = json.loads(line)
            name, phase = row['run'], row['checkpoint']
            if runs[name]['reject']:
                continue
            key = (name, phase, row['pid'])
            if row['category'] == 'rollup':
                assert key not in identities and row['exit'] == 0 and not row['outside']
                identities.add(key)
                totals[name][phase] += row['Pss']
                reconcile()
                current = row
                sums = Counter()
            else:
                assert (current['run'], current['checkpoint'], current['pid']) == key
                assert row['start_ticks'] == current['start_ticks']
                sums.update({k: row[k] for k in FIELDS})
            if phase == 'idle' and row['category'] != 'rollup':
                idle[name][row['arm']].add((row['category'], row['device'], row['inode']))
            if row['category'] != 'rollup' and row['inode']:
                assert row['offset'] >= 0 and '/' not in row['category']
    reconcile()
    for name, run in runs.items():
        if not run['reject']:
            assert not run['borrow'] and run['driver'] == 'launcher'
            assert all(inputs[k] == v for k, v in run['binaries'].items())
            assert set(run['exit']) == set(run['startup'])
            assert all(code == 0 for code in run['exit'].values())
            assert all(run['pss'][k] > 0 for k in ('recalc', 'undo-save', 'idle'))
            for arm in run['startup']:
                assert run['pss']['launch-'+arm] > 0 and run['pss']['frame-'+arm] > 0
                assert 'closed-'+arm in run['pss']
            for label, pss in run['pss'].items():
                assert totals[name][label] == pss
            assert run['pss']['idle'] > 0
            order = name.split('-')[0]
            assert set(idle[name]) == set(run['exit'])
            for arm, maps in idle[name].items():
                labels = {m[0] for m in maps}
                assert ('ziran-ui' if arm.startswith('A') else 'werk') in labels
                if arm[0] in 'AB':
                    assert any(k.startswith('libspreadsheet-') for k in labels)
            if order in ('AB', 'BA'):
                common = idle[name]['A'] & idle[name]['B']
                assert any(m[0].startswith('libspreadsheet-') for m in common)
            if order == 'AA':
                images = {m for maps in idle[name].values() for m in maps
                          if m[0].startswith('memfd:ziran-image')}
                assert len(images) == 2
            counts[order].append(run['pss']['idle'])
    for order in ['A', 'B', 'AB', 'BA', 'AA', 'CD']:
        values = counts[order]
        print(order, values, median(values) if values else None)
        assert len(values) >= 3


if __name__ == '__main__':
    audit()
