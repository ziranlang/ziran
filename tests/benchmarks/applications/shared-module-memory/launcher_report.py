"""Check the recorded private and opt-in Linux launch trials, in KiB."""
import json
from pathlib import Path
from statistics import median
import sys


def load(directory, app, shared):
    trials = []
    with (directory / f'{app}-instances.jsonl').open() as stream:
        for line in stream:
            trial = json.loads(line)
            samples = trial['samples']
            pids = [row['pid'] for row in samples['4']]
            if trial['app'] != app or len(set(pids)) != 4:
                raise ValueError('wrong app or repeated process')
            for n in (1, 2, 4):
                rows = samples[str(n)]
                if len(rows) != n or [r['pid'] for r in rows] != pids[:n]:
                    raise ValueError('changed process population')
                if any(len(r['images']) != 1 or r['image_pss'] <= 0 for r in rows):
                    raise ValueError('missing or ambiguous snapshot')
                backing = {tuple(r['images'][0]) for r in rows}
                if len(backing) != (1 if shared else n):
                    raise ValueError(f'{app} unexpected backing count at {n}')
            trials.append(trial)
    return trials


def report(root, app):
    private = load(root / 'private-launch', app, False)
    shared = load(root / 'shared-launch', app, True)
    if not private or len(private) != len(shared):
        raise ValueError('unpaired trials')
    if any(t['hashes'] != private[0]['hashes'] for t in private + shared):
        raise ValueError('different builds')
    print(app, len(private), 'pairs, KiB. Windows, metric, private, shared, paired saving')
    for n in ('1', '2', '4'):
        for metric in ('pss', 'image_pss', 'private'):
            def totals(arm):
                return [sum(row[metric] for row in t['samples'][n]) for t in arm]
            a, b = totals(private), totals(shared)
            print(n, metric, median(a), median(b), median(x-y for x, y in zip(a, b)))


if __name__ == '__main__':
    for name in ('breeze', 'workbook'):
        report(Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent/'results', name)
