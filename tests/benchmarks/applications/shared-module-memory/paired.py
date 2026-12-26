"""Balanced real editor trials. Retain rejected pairs and per-process rollups."""
import gzip
import json
import math
import os
import random
import statistics
import sys
from baseline import HERE, HOST, IMAGES, ROOT, digest

OUT = HERE / 'results/editor'
SEED = 28467


def fingerprints(order):
    paths = [HOST, IMAGES[0], IMAGES[-1], ROOT/'build/ziran-run']
    if 'A' in order:
        paths += [ROOT/'build/ziran-ui', ROOT/'build/ziran-compile']
    return {p.name: digest(p) for p in paths}


def measure(order, repeats):
    import baseline_pilot as pilot
    from documents import fixture, check
    if order not in ('B', 'AB', 'CD') or repeats < 4 or repeats % 4:
        raise ValueError('use B, AB or CD and complete blocks of four')
    pilot.fixture, pilot.check = fixture, check
    os.umask(0o077)
    OUT.mkdir(parents=True, exist_ok=True)
    assert b'ZX_BENCH_BORROW_GUEST' in HOST.read_bytes()
    fixed = fingerprints(order)
    log = OUT / (order+'.jsonl')
    previous = [json.loads(x) for x in log.read_text().splitlines()] if log.exists() else []
    assert all(x['inputs'] == fixed and x['planned'] == repeats for x in previous)
    raw = OUT / (order+'.jsonl.gz')
    if raw.exists():
        with gzip.open(raw, 'rt') as stream:
            observed = {json.loads(line)['run'] for line in stream}
        expected = {r['run'] for x in previous for r in x['arms'].values()}
        if observed - expected:
            raise ValueError('unpaired rollups left by interrupted run')
    elif previous:
        raise ValueError('missing rollups')
    rng = random.Random(SEED)
    # Balance which loader goes first within each launch order.
    first = [0] * repeats
    for parity in range(2):
        choices = [i % 2 for i in range(len(first[parity::2]))]
        rng.shuffle(choices)
        first[parity::2] = choices
    for i in range(len(previous), repeats):
        launch = order[::-1] if i % 2 else order
        pair = dict(index=i, planned=repeats, order=launch, inputs=fixed, arms={}, reject=[])
        for mode in (['eager','borrowed'], ['borrowed','eager'])[first[i]]:
            if mode == 'borrowed':
                os.environ['ZX_BENCH_BORROW_GUEST'] = '1'
            else:
                os.environ.pop('ZX_BENCH_BORROW_GUEST', None)
            run = dict(run=f'{order}-{i}-{mode}', pss={}, reject=[], startup={}, exit={})
            ledger = []
            try:
                pilot.scenario(launch, run, ledger)
            except Exception as exc:
                run['reject'].append(type(exc).__name__)
                print(type(exc).__name__, str(exc)[:150], flush=True)
            if fingerprints(order) != fixed:
                run['reject'].append('input changed')
            if any(run['exit'].values()):
                run['reject'].append('abnormal exit')
            if run['reject']:
                pair['reject'].append(mode)
            pair['arms'][mode] = run
            with gzip.open(raw, 'at') as stream:
                for row in ledger:
                    if row['category'] == 'rollup':
                        print(json.dumps(row, separators=(',',':')),file=stream)
        with log.open('a') as stream:
            print(json.dumps(pair), file=stream)
        print(i, launch, pair['reject'], [r['pss'].get('idle') for r in pair['arms'].values()], flush=True)
        if 'input changed' in [reason for x in pair['arms'].values() for reason in x['reject']]:
            raise SystemExit('input changed')


def summary(path):
    rows = [json.loads(x) for x in path.read_text().splitlines()]
    keep = [x['arms'] for x in rows if not x['reject']]
    print(path.stem, len(keep), 'accepted of', len(rows))
    if not keep:
        return
    for key in ['recalc', 'undo-save', 'idle', *sorted(keep[0]['eager']['startup'])]:
        def values(mode):
            return [r[mode]['startup'][key]['frame_ms'] if len(key)==1 else r[mode]['pss'][key] for r in keep]
        a, b = values('eager'), values('borrowed')
        diff = [x-y for x,y in zip(a,b)]
        rng = random.Random(SEED)
        boots = sorted(statistics.median(rng.choices(diff,k=len(diff))) for _ in range(10000))
        print(key, 'medians', statistics.median(a), statistics.median(b), 'paired saved', round(statistics.median(diff),2),
              'CI', round(boots[249],2), round(boots[9749],2), 'worst', round(min(diff),2),
              'p95', *(sorted(x)[math.ceil(len(x)*.95)-1] for x in (a,b)))


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('document checks require assertions')
    if len(sys.argv) == 3:
        measure(sys.argv[1], int(sys.argv[2]))
    for path in sorted(OUT.glob('*.jsonl')):
        summary(path)
