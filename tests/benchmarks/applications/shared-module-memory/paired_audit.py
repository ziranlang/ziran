"""Audit paired editor JSONL and adjacent .gz rollups without loading the driver.

Run with one or more .jsonl paths (default results/editor/*.jsonl). Positive
paired differences mean eager minus borrowed. Balance is reported separately
from data integrity so incomplete and rejected experiments remain reviewable.
"""
from collections import Counter, defaultdict
import gzip
import json
import math
from pathlib import Path
import re
from statistics import median
import sys

from overlap_review import stats


MODES = ('eager', 'borrowed')
STAGES = ('recalc', 'undo-save', 'idle')
WORKLOADS = {'AB': 'primary workbook pair', 'B': 'Werkzeug',
             'CD': 'unrelated Calculator/Calendar'}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def checkpoints(order):
    active = set()
    for app in order:
        active.add(app)
        yield 'launch-' + app, active.copy()
        yield 'frame-' + app, active.copy()
    for stage in STAGES:
        yield stage, active.copy()
    for app in order:
        active.remove(app)
        yield 'closed-' + app, active.copy()


def verify(run, order, rows):
    name = run['run']
    expected = dict(checkpoints(order))
    complete = not run['reject']
    if complete:
        require(set(run['pss']) == set(expected), f'{name} checkpoints')
        require(run['exit'] == dict.fromkeys(order, 0), f'{name} exit')
        require(set(run['startup']) == set(order), f'{name} startup')
    totals = Counter()
    dirty = Counter()
    seen = set()
    identities = {}
    present = defaultdict(set)
    documents = {}
    for row in rows:
        stage, app, pid = row['checkpoint'], row['arm'], row['pid']
        where = f'{name} {stage} {app}'
        require(row['category'] == 'rollup' and app in expected.get(stage, ()), where)
        require(pid > 0 and (stage, pid) not in seen, f'{where} duplicate or invalid PID')
        seen.add((stage, pid))
        identity = app, row['start_ticks']
        require(identity[1] > 0 and identities.setdefault(pid, identity) == identity,
                f'{where} process identity')
        require(0 <= row['Private_Dirty'] <= row['Pss'] <= row['Rss'], f'{where} memory')
        totals[stage] += row['Pss']
        dirty[stage] += row['Private_Dirty']
        present[stage].add(app)
        doc = row['document']
        if app in ('A', 'B'):
            require(isinstance(doc, str) and re.fullmatch('[0-9a-f]{64}', doc),
                    f'{where} document digest')
            require(doc == documents.setdefault((stage, app), doc), f'{where} document mismatch')
        else:
            require(doc is None, f'{where} unexpected document')
        if complete:
            require(not row['outside'] and not row['SwapPss'], f'{where} jitter or swap')
            frame = run['startup'][app]['frame_ms']
            require(math.isfinite(frame) and frame > 0 and
                    row['frame_ms'] == (None if stage == 'launch-' + app else frame),
                    f'{where} frame time')
    # A failed sample may leave partial ledger rows without a published total.
    for stage, total in run['pss'].items():
        require(stage in expected and totals[stage] == total, f'{name} {stage} PSS')
        if complete:
            require(present[stage] == expected[stage] and (not expected[stage] or total > 0),
                    f'{name} {stage} participants')
    if not complete:
        return
    owners = {}
    for (stage, app), doc in documents.items():
        require(owners.setdefault(doc, app) == app, f'{name} shared document')
        initial = documents['frame-' + app, app]
        if stage.startswith(('launch-', 'frame-')):
            require(doc == initial, f'{name} changed before edit')
        else:
            require(doc != initial, f'{name} missing edit')
            if stage != 'recalc':
                require(doc == documents['undo-save', app], f'{name} changed after save')
    values = {app + '_frame_ms': run['startup'][app]['frame_ms'] for app in order}
    for stage in STAGES:
        values[stage + '_kib'] = totals[stage]
        values[stage + '_private_dirty_kib'] = dirty[stage]
    return values


def balance(counts, scenario):
    orders = sorted({scenario, scenario[::-1]})
    cells = {order: {m: counts[order, m] for m in MODES} for order in orders}
    sizes = [count for modes in cells.values() for count in modes.values()]
    return dict(first=cells, balanced=min(sizes) > 0 and len(set(sizes)) == 1)


def review(path):
    ledger = defaultdict(list)
    with gzip.open(str(path) + '.gz', 'rt') as stream:
        for row in map(json.loads, stream):
            ledger[row['run']].append(row)
    rollups = sum(map(len, ledger.values()))
    attempted, accepted = Counter(), Counter()
    rejected = []
    samples = defaultdict(list)
    scenario = path.stem
    require(scenario in WORKLOADS, f'unknown workload {scenario}')
    with path.open() as stream:
        for index, pair in enumerate(map(json.loads, stream)):
            order = pair['order']
            require(pair['index'] == index and order == (scenario[::-1] if index % 2 else scenario),
                    f'pair {index} index or launch order')
            if index == 0:
                fixed = pair['inputs']
                planned = pair.get('planned')
            require(pair.get('planned') == planned, f'pair {index} planned count')
            if planned is not None:
                require(type(planned) is int and planned % 4 == 0 and index < planned,
                        f'pair {index} invalid plan')
            require(fixed and pair['inputs'] == fixed, f'pair {index} inputs')
            arms = pair['arms']
            require(set(arms) == set(MODES), f'pair {index} modes')
            failures = {m: r['reject'] for m, r in arms.items() if r['reject']}
            require(sorted(pair['reject']) == sorted(failures), f'pair {index} rejection mismatch')
            first, second = arms
            attempted[order, first] += 1
            values = {}
            times = {}
            for mode, run in arms.items():
                name = run['run']
                require(name == f'{scenario}-{index}-{mode}', f'pair {index} run ID')
                rows = ledger.pop(name, [])
                values[mode] = verify(run, order, rows)
                times[mode] = [r['sample_ns'] for r in rows]
            if times[first] and times[second]:
                require(max(times[first]) < min(times[second]), f'pair {index} mode order')
            if failures:
                rejected.append(dict(index=index, order=order, reasons=failures))
                continue
            accepted[order, first] += 1
            for key, eager in values['eager'].items():
                samples[key].append((eager, values['borrowed'][key]))
    require(not ledger, 'orphan rollups')
    require(attempted, 'empty dataset')
    count = sum(accepted.values())
    attempts = sum(attempted.values())
    scheduled = balance(attempted, scenario)
    if planned == attempts:
        require(scheduled["balanced"], "unbalanced completed schedule")
    kept = balance(accepted, scenario)
    metrics = {key: stats(pairs) for key, pairs in samples.items()}
    for stage in STAGES:
        key = stage + '_kib'
        if key in metrics:
            metrics[key]['paired_percent'] = round(median(100 * (a-b) / a for a, b in samples[key]), 2)
    return dict(dataset=path.name, workload=WORKLOADS[scenario], attempts=attempts, planned=planned,
                accepted=count, rejected=rejected, rollups=rollups, modes=MODES,
                attempted_balance=scheduled, accepted_balance=kept,
                exploratory=count < 12 or not kept['balanced'] or planned not in (None, attempts), metrics=metrics)


if __name__ == '__main__':
    paths = list(map(Path, sys.argv[1:])) or sorted((Path(__file__).parent / 'results/editor').glob('*.jsonl'))
    if not paths:
        sys.exit('No editor trials found')
    print(json.dumps([review(path) for path in paths], indent=2, allow_nan=False))
