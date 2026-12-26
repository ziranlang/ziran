"""Independent audit of paired logs. Does not import the trial driver."""
from collections import Counter, defaultdict
import gzip
import json
import math
from pathlib import Path
from random import Random
import re
from statistics import median
import sys


def clean(value):
    if isinstance(value, dict):
        for key, child in value.items():
            clean(key)
            if key == 'document' and child is not None:
                assert re.fullmatch('[a-f0-9]{64}', child), 'unhashed document'
            clean(child)
    elif isinstance(value, list):
        for child in value:
            clean(child)
    elif isinstance(value, str):
        assert not re.search(r'[/\\@]|0x[0-9a-fA-F]{6,}|[\r\n]|password|token|secret',value,re.I), 'privacy scan'
    elif isinstance(value, float):
        assert math.isfinite(value)


def stats(samples):
    eager, borrowed = zip(*samples)
    delta = [a-b for a,b in samples]
    n = len(delta)
    rng = Random(28467)
    distribution = []
    for _ in range(10000):
        distribution.append(median(delta[int(rng.random()*n)] for _ in range(n)))
    distribution.sort()
    return dict(medians=[median(eager), median(borrowed)], paired=round(median(delta),2),
                bootstrap95=[round(distribution[i],2) for i in (249,9749)],
                worst=round(min(delta),2), p95=[sorted(x)[(95*n-1)//100] for x in (eager,borrowed)])


def review(path):
    totals = defaultdict(Counter)
    seen = set()
    present = defaultdict(set)
    bad = set()
    with gzip.open(str(path)+'.gz','rt') as stream:
        for row in map(json.loads,stream):
            clean(row)
            run, stage = row['run'], row['checkpoint']
            assert row['category']=='rollup' and 0 <= row['Pss'] <= row['Rss']
            key = run, stage, row['pid']
            assert key not in seen and row['start_ticks']>0
            seen.add(key)
            if row['outside'] or row['SwapPss']:
                bad.add(run)
            totals[run][stage] += row['Pss']
            present[run,stage].add(row['arm'])
    values = defaultdict(list)
    inputs = None
    accepted = 0
    trials = 0
    names = set()
    with path.open() as stream:
        for pair in map(json.loads,stream):
            clean(pair)
            assert trials == pair['index']
            trials += 1
            inputs = inputs or pair['inputs']
            assert pair['inputs'] == inputs
            arms = pair['arms']
            assert set(arms) == {'eager','borrowed'}
            assert set(pair['reject']) == {mode for mode,run in arms.items() if run['reject']}
            for mode, trial in arms.items():
                name = trial['run']
                assert name not in names and name.endswith('-'+mode)
                names.add(name)
                if pair['reject']:
                    continue
                assert name not in bad and set(trial['exit']) == set(pair['order'])
                assert not any(trial['exit'].values())
                assert totals[name] == Counter(trial['pss'])
                for stage in ('idle','recalc','undo-save'):
                    assert present[name,stage] == set(pair['order'])
            if pair['reject']:
                continue
            accepted += 1
            runs = [arms[m] for m in ('eager','borrowed')]
            for stage in ('idle','recalc','undo-save'):
                values[stage+'_kib'].append([totals[r['run']][stage] for r in runs])
            for app in pair['order']:
                values[app+'_frame_ms'].append([r['startup'][app]['frame_ms'] for r in runs])
    assert set(totals) <= names and trials
    return dict(dataset=path.name, exploratory=True, attempts=trials, accepted=accepted,
                rollups=len(seen), privacy_scan='passed', metrics={k:stats(v) for k,v in values.items()})


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('audit requires assertions')
    print(json.dumps(review(Path(sys.argv[1])),indent=2))
