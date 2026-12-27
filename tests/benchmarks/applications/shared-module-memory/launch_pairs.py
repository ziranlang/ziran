"""Balanced Linux launch trials. Use a fresh output path for each build and app."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
import json
import math
import os
from pathlib import Path
import random
from statistics import median
import sys
import tempfile
import time
from threading import Event

import baseline_pilot as pilot
from baseline_proc import mappings, rollup, stat, tree
from instances import MissingImage, measure, close, enter, documents
from editor_cycles import spreadsheet_provider, wait_replacement
from editor_stress import retry_sample
from overlap_review import stats


class BuildChanged(Exception):
    pass


def fingerprint(folder, kind):
    files = [folder/f'build/{kind}.zx', pilot.ROOT/'build/ziran-ui', pilot.ROOT/'build/ziran-compile']
    return {p.name: pilot.digest(p) for p in files}


def checkpoint(apps, shared):
    # Only the newly launched window can still be awaiting its first image.
    deadline = time.monotonic() + 8
    while True:
        try:
            return retry_sample(apps, lambda: read_checkpoint(apps, shared))
        except MissingImage as exc:
            if exc.pid != apps[-1]['proc'].pid or time.monotonic() >= deadline:
                raise
            time.sleep(.05)


def read_checkpoint(apps, shared):
    rows = measure(apps)
    for app, row in zip(apps, rows):
        pid = row['pid']
        if list(tree(pid)) != [pid]:
            raise RuntimeError('unexpected helper')
        info = stat(pid)
        maps, count = mappings(pid)
        regions = [(dev, ino, offset, perms) for name, dev, ino, offset, perms in maps
                   if 'memfd:ziran-image' in name]
        if len(regions) != 1 or regions[0][2] or 'w' in regions[0][3] or 'x' in regions[0][3]:
            raise RuntimeError(f'unexpected image mappings {regions}')
        row.update(start=info['start_ticks'], ticks=info['user_ticks'] + info['system_ticks'],
                   minor=info['minflt'], major=info['majflt'], maps=count, frame_ms=app['frame_ms'],
                   peak_to_frame=app['peak'], edit_ms=app.get('edit_ms'), region=regions[0])
    if len({tuple(row['region'][:2]) for row in rows}) != (1 if shared else len(rows)):
        raise RuntimeError('unexpected backing count')
    return rows


def combined_pss(active):
    pids = {pid for app in active for pid in tree(app['proc'].pid)}
    total = 0
    for pid in pids:
        memory = rollup(pid)
        if memory['SwapPss']:
            raise RuntimeError('swap during peak sampling')
        total += memory['Pss']
    return total


def monitor(apps, stop, peaks):
    while not stop.is_set():
        active = apps[:]
        if active:
            total = retry_sample(active, lambda: combined_pss(active), during_exec=True)
            peaks[len(active)] = max(total, peaks.get(len(active), 0))
        stop.wait(.05)


def include_checkpoints(samples):
    """Count every observed high water mark, without adding asynchronous peaks."""
    peak = 0
    corrected = 0
    for n in sorted(samples, key=int):
        group = samples[n]
        observed = group[-1]['combined_peak']
        frames = [p['peak_to_frame'] for p in group]
        if any(type(value) is not int or value <= 0 for value in [observed, *frames]):
            raise ValueError('invalid peak sample')
        peak = max(peak, observed, sum(p['pss'] for p in group), *frames)
        if observed < peak:
            group[-1]['combined_peak'] = peak
            corrected += 1
    return corrected


def arm(folder, kind, shared, hashes, count, inputs):
    samples = {}
    with tempfile.TemporaryDirectory() as tmp, pilot.server() as (name, conn), ExitStack() as stack:
        apps, peaks, stop = [], {}, Event()
        pool = stack.enter_context(ThreadPoolExecutor(max_workers=1))
        sampler = pool.submit(monitor, apps, stop, peaks)
        stack.callback(stop.set)
        for i in range(count):
            env = pilot.profile(Path(tmp)/str(i), name)
            pilot.native_environment(env)
            if shared:
                env['ZIRAN_SHARE_IMAGE'] = '1'
            command = [pilot.ROOT/'build/ziran-compile', 'run', f'build/{kind}.zx']
            if kind == 'workbook':
                path = documents.fixture(env, 'A', 17+i)
                command.extend(['--', path])
            previous = {w.id for w in conn.screen().root.query_tree().children}
            app = dict(env=env, start=time.monotonic(),
                       proc=stack.enter_context(pilot.process(command, env=env, cwd=folder)))
            apps.append(app)
            pilot.opened(conn, app, previous)
            if pilot.digest(Path('/proc')/str(app['proc'].pid)/'exe') != hashes['ziran-ui']:
                raise BuildChanged('renderer changed')
            if kind == 'workbook':
                time.sleep(1)
                with path.open('rb') as previous_file:
                    inode = os.fstat(previous_file.fileno())
                    start = time.monotonic()
                    enter(conn, app, 101+i)
                    app['path'] = path
                    wait_replacement(app, inode, interval=.01)
                    app['edit_ms'] = round(1000*(time.monotonic()-start), 2)
                documents.check(env, path, 101+i)
            time.sleep(1.6)
            if i+1 in (1, 2, count):
                samples[str(i+1)] = checkpoint(apps, shared)
        stop.set()
        sampler.result()
        # Fingerprint outside the measured interval, while every mapping is live.
        if kind == 'workbook':
            for app in apps:
                provider = spreadsheet_provider(app)
                if inputs.setdefault('provider', provider) != provider:
                    raise BuildChanged('spreadsheet provider changed')
        for n, group in samples.items():
            group[-1]['combined_peak'] = max(peaks[k] for k in range(1, int(n)+1))
        include_checkpoints(samples)
        for i, app in reversed(list(enumerate(apps))):
            close(conn, app)
            if kind == 'workbook':
                documents.check(app['env'], app['path'], 101+i)
    return samples


def run(out, kind, count, pairs, resume=False):
    if not __debug__ or kind not in ('breeze', 'workbook') or count not in (2, 5):
        raise ValueError('expected breeze or workbook and 2 or 5 windows')
    os.umask(0o077)
    os.environ.pop('ZIRAN_SHARE_IMAGE', None)
    folder = pilot.A if kind == 'workbook' else pilot.ROOT.parents[1]/'waozi/breeze'
    order = [i % 2 for i in range(pairs)]
    random.Random(28467).shuffle(order)
    first, retry = 0, 0
    accepted_inputs = {}
    if resume:
        with out.open() as stream:
            prior = [json.loads(line) for line in stream]
        last = prior[-1]
        rejected = {(r['pair'], r['attempt']) for r in prior if 'reject' in r}
        accepted = [r for r in prior if (r['pair'], r['attempt']) not in rejected]
        if accepted and kind == 'workbook':
            validate_inputs(accepted)
            if 'provider' not in accepted[0]:
                raise ValueError('cannot resume legacy Workbook trials')
            accepted_inputs['provider'] = accepted[0]['provider']
        if 'reject' not in last or last['app'] != kind or last['pair'] >= pairs:
            raise ValueError('resume only a rejected pair in the same experiment')
        first, retry = last['pair'], last['attempt'] + 1
        if any(list(r['samples'])[-1] != str(count) for r in prior if 'samples' in r):
            raise ValueError('different window count')
    with out.open('a' if resume else 'x') as stream:
        for i, reverse in enumerate(order[first:], first):
            start_attempt = retry if i == first else 0
            for attempt in range(start_attempt, start_attempt+4):
                hashes = fingerprint(folder, kind)
                inputs = dict(accepted_inputs)
                for shared in [False, True][::-1 if reverse else 1]:
                    row = dict(app=kind, pair=i, attempt=attempt, shared=shared, hashes=hashes)
                    try:
                        row['samples'] = arm(folder, kind, shared, hashes, count, inputs)
                        row.update(inputs)
                        if fingerprint(folder, kind) != hashes:
                            raise BuildChanged('build changed')
                    except BuildChanged:
                        row['reject'] = 'build changed'
                    except Exception as exc:
                        row['reject'] = type(exc).__name__
                        raise
                    finally:
                        print(json.dumps(row), file=stream, flush=True)
                    if 'reject' in row:
                        print(i, attempt, row['reject'], flush=True)
                        break
                    print(i, shared, sum(r['pss'] for r in row['samples'][str(count)]), flush=True)
                else:
                    accepted_inputs = inputs
                    break
            else:
                raise BuildChanged('repeated rebuilds')


def validate_inputs(rows):
    if any('provider' in row for row in rows):
        for row in rows:
            provider = row.get('provider')
            if (row['app'] != 'workbook' or not isinstance(provider, dict)
                    or set(provider) != {'key', 'sha256'}
                    or any(not isinstance(v, str) or len(v) != 64 or
                           any(c not in '0123456789abcdef' for c in v) for v in provider.values())):
                raise ValueError('invalid or missing spreadsheet provider')
            if provider != rows[0]['provider']:
                raise ValueError('spreadsheet provider changed across trials')
    elif rows[0]['app'] == 'workbook':
        print('legacy samples without spreadsheet provider identity')
    for row in rows:
        for group in row['samples'].values():
            for sample in group:
                if not (0 < sample['image_pss'] <= sample['pss'] <= sample['rss']
                        and 0 <= sample['private'] <= sample['pss']):
                    raise ValueError('invalid memory sample')
                for key in ('frame_ms', 'edit_ms') if row['app'] == 'workbook' else ('frame_ms',):
                    value = sample[key]
                    if type(value) not in (int, float) or not math.isfinite(value) or value <= 0:
                        raise ValueError('invalid timing sample')


def audit(path):
    with path.open() as stream:
        records = [json.loads(line) for line in stream]
    rejected = {(r['pair'], r['attempt']) for r in records if 'reject' in r}
    rows = [r for r in records if (r['pair'], r['attempt']) not in rejected]
    print('discarded attempts', sorted(rejected))
    if len(rows) != 24 or sum(r['shared'] for r in rows[::2]) != 6:
        raise ValueError('expected 12 balanced pairs')
    if list(rows[0]["samples"]) not in (["1", "2"], ["1", "2", "5"]):
        raise ValueError("unexpected checkpoints")
    validate_inputs(rows)
    pairs = []
    for i in range(12):
        pair = rows[2*i:2*i+2]
        if pair[0]['shared'] == pair[1]['shared']:
            raise ValueError('duplicate arm')
        for r in pair:
            if ('reject' in r or r['pair'] != i or r['hashes'] != pair[0]['hashes'] or r['attempt'] != pair[0]['attempt']
                    or r['hashes'][r['app']+'.zx'] != rows[0]['hashes'][rows[0]['app']+'.zx']
                    or r['app'] != rows[0]['app'] or r['samples'].keys() != rows[0]['samples'].keys()):
                raise ValueError('unmatched trials')
            previous = []
            for n, group in r['samples'].items():
                ids = [(p['pid'], p['start']) for p in group]
                if len(group) != int(n) or len(set(ids)) != int(n) or ids[:len(previous)] != previous:
                    raise ValueError('inconsistent processes')
                previous = ids
                if len({tuple(p['region'][:2]) for p in group}) != (1 if r['shared'] else int(n)):
                    raise ValueError('wrong number of backing objects')
                for p in group:
                    if p['images'] != [p['region'][:2]] or p['region'][2:] != [0, 'r--p']:
                        raise ValueError('unexpected mapping')
        pairs.append(sorted(pair, key=lambda r: r['shared']))
    corrected = sum(include_checkpoints(r['samples']) for r in rows)
    print('peaks raised to observed checkpoints', corrected)
    builds = Counter(tuple(sorted(a['hashes'].items())) for a, _ in pairs)
    print('pairs by build', builds)
    for build in builds:
        cohort = [(a, b) for a, b in pairs if tuple(sorted(a['hashes'].items())) == build]
        first = cohort[0][0]
        population = list(first['samples'])[-1]
        amounts = [sum(p['pss'] for p in a['samples'][population]) -
                   sum(p['pss'] for p in b['samples'][population]) for a, b in cohort]
        print('build', first['hashes']['ziran-ui'][:12], first['hashes']['ziran-compile'][:12],
              'net savings KiB', amounts, 'median', median(amounts))
    for n in rows[0]['samples']:
        fields = ['pss', 'private', 'image_pss', 'frame_ms', 'peak_to_frame', 'combined_peak', 'ticks', 'minor', 'major']
        if rows[0]['app'] == 'workbook':
            fields.append('edit_ms')
        for field in fields:
            def value(r):
                group = r['samples'][n]
                if field in ('frame_ms', 'peak_to_frame', 'combined_peak', 'edit_ms'):
                    return group[-1][field]
                return sum(p[field] for p in group)
            print(n, field, stats([[value(a), value(b)] for a, b in pairs]))
    for field in ('frame_ms', 'edit_ms'):
        if rows[0]['app'] != 'workbook' and field == 'edit_ms':
            continue
        for shared in (False, True):
            values = sorted(p[field] for r in rows if r['shared'] == shared
                            for p in list(r['samples'].values())[-1])
            print(field, shared, len(values), median(values), values[(95*len(values)-1)//100], max(values))


if __name__ == '__main__':
    if len(sys.argv) == 2:
        audit(Path(sys.argv[1]))
    else:
        if len(sys.argv) != 5 and sys.argv[5:] != ['--resume']:
            raise SystemExit('launch_pairs.py LEDGER [APP COUNT PAIRS [--resume]]')
        run(Path(sys.argv[1]), sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), len(sys.argv) == 6)
