"""Balanced real editor trials. Retain rejected pairs and per-process rollups."""
import gzip
import json
import os
import random
from pathlib import Path
import sys
from baseline import HERE, HOST, IMAGES, ROOT, digest

OUT = Path(os.environ.get('ZX_EDITOR_OUT', HERE / 'results/editor'))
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
    host = HOST.read_bytes()
    if b'ZX_BENCH_BORROW_GUEST' not in host or host.count(IMAGES[-1].read_bytes()) != 1:
        raise ValueError('expected selector host with one matching Workbook guest')
    del host
    fixed = fingerprints(order)
    log = OUT / (order+'.jsonl')
    previous = [json.loads(x) for x in log.read_text().splitlines()] if log.exists() else []
    assert all(x['inputs'] == fixed and x['planned'] == repeats for x in previous)
    raw = OUT / (order+'.jsonl.gz')
    if previous:
        from paired_audit import review
        review(log)
    elif raw.exists():
        raise ValueError('rollups without a paired trial log')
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
    from paired_audit import review
    report = review(path)
    print(path.stem, report['accepted'], 'accepted of', report['attempts'])
    for key, values in report['metrics'].items():
        print(key, 'medians', *values['medians'], 'paired saved', values['paired'],
              'CI', *values['bootstrap95'], 'worst', values['worst'], 'p95', *values['p95'])


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('document checks require assertions')
    if len(sys.argv) == 3:
        measure(sys.argv[1], int(sys.argv[2]))
    elif len(sys.argv) != 1:
        raise SystemExit('usage: paired.py [B|AB|CD REPEATS]')
    for path in sorted(OUT.glob('*.jsonl')):
        if len(sys.argv) == 1 or path.stem == sys.argv[1]:
            summary(path)
