"""Summarize costs for accepted pairs from sampled process rollups."""
from collections import Counter, defaultdict
import gzip
import json
from pathlib import Path
import sys

from overlap_review import review, stats


def costs(path):
    audit = review(path)
    totals = defaultdict(Counter)
    checkpoints = defaultdict(Counter)
    with gzip.open(str(path) + '.gz', 'rt') as source:
        for row in map(json.loads, source):
            name = row['run']
            stage = row['checkpoint']
            if stage.startswith('closed-'):
                continue
            checkpoints[name][stage] += row['Pss']
            if stage == 'idle':
                for key in ('Private_Dirty', 'Private_Clean', 'minflt', 'majflt', 'vmas'):
                    totals[name][key] += row[key]
                totals[name]['cpu_ticks'] += row['user_ticks'] + row['system_ticks']
    samples = defaultdict(list)
    with path.open() as source:
        for pair in map(json.loads, source):
            if pair['reject']:
                continue
            names = [pair['arms'][mode]['run'] for mode in ('eager', 'borrowed')]
            for name in names:
                totals[name]['checkpoint_peak'] = max(checkpoints[name].values())
            for key in totals[names[0]]:
                samples[key].append([totals[name][key] for name in names])
    if not samples:
        raise ValueError('no accepted trials')
    idle = audit['metrics']['idle_kib']
    audit['idle_saving_percent_of_eager_median'] = round(100 * idle['paired'] / idle['medians'][0], 3)
    audit['metrics'].update({key: stats(values) for key, values in samples.items()})
    return audit


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('rollup verification requires assertions')
    for argument in sys.argv[1:]:
        print(json.dumps(costs(Path(argument)), indent=2))
