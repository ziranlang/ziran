"""Summarize the retained same-app trials in MiB."""
import json
import sys
from pathlib import Path
from statistics import median


def total(trial, count, field):
    return sum(row[field] for row in trial['samples'][str(count)]) / 1024


def report(kind, directory):
    path = directory / f'{kind}-instances.jsonl'
    with path.open() as stream:
        trials = [json.loads(line) for line in stream]
    if not trials:
        raise ValueError(f'no {kind} trials')
    for trial in trials:
        if trial['app'] != kind or trial['hashes'] != trials[0]['hashes']:
            raise ValueError('mixed application builds')
        for count in (1, 2, 4):
            rows = trial['samples'][str(count)]
            if len(rows) != count or len({r['pid'] for r in rows}) != count:
                raise ValueError('missing or duplicate instance')
            if [r['pid'] for r in rows] != [r['pid'] for r in trial['samples']['4'][:count]]:
                raise ValueError('instance changed')
    print(kind, len(trials), 'trials. Windows, PSS, private, image PSS, distinct image files')
    for count in (1, 2, 4):
        values = [median(total(t, count, k) for t in trials) for k in ('pss', 'private', 'image_pss')]
        files = {len({tuple(f) for row in t['samples'][str(count)] for f in row['images']}) for t in trials}
        print(count, *(round(v, 2) for v in values), sorted(files))
    extra = [(total(t, 4, 'pss') - total(t, 1, 'pss')) / 3 for t in trials]
    print('Median cost per additional instance', round(median(extra), 2))


if __name__ == '__main__':
    for app in ('workbook', 'breeze'):
        report(app, Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent/'results')
