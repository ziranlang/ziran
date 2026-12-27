"""Follow the same two Linux editor processes through repeated saves and idle periods."""
from contextlib import ExitStack
import argparse
import json
import math
import os
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

from baseline_proc import stat
from editor_cycles import (backing, check_replacement, finish_editor, guest_range,
                           pilot, save, spreadsheet_provider, start_editor)
from editor_stress import focus_editor, require_alive, sample_tree


def identity(app):
    pid = app['proc'].pid
    return pid, stat(pid)['start_ticks']


def edit(conn, app, value):
    focus_editor(conn, app)
    env, path = app['env'], app['path']
    keys = ['ctrl+Home', *str(value)]
    if value == 6165:
        with path.open('rb') as old:
            pilot.keys(env, 'ctrl+Home', '6', '1', '6')
            check_replacement(app, os.fstat(old.fileno()), 616, timeout=30)
        keys = ['5']
    # Pin every observed generation until the edit completes. An autosave
    # followed by Ctrl+S can otherwise recycle the original inode.
    with ExitStack() as files:
        old = files.enter_context(path.open('rb'))
        subprocess.run(['xdotool', 'key', '--delay', '30', *keys, 'Return', 'ctrl+s'],
                       env=env, check=True, timeout=30)
        deadline = time.monotonic()+30
        prefixes = []
        while True:
            require_alive(app)
            if os.path.samestat(os.fstat(old.fileno()), path.stat()):
                if time.monotonic() >= deadline:
                    break
                time.sleep(.02)
                continue
            old = files.enter_context(path.open('rb'))
            actual = pilot.values(env, path)
            if actual == [str(value), str(2*value)]:
                app['value'] = value
                return prefixes
            if (len(actual) != 2 or not actual[0].isdigit() or not str(value).startswith(actual[0])
                    or actual[1] != str(2*int(actual[0])) or len(prefixes) >= len(str(value))):
                raise ValueError(f'bad edit {value}: {actual}')
            prefixes.append(int(actual[0]))
        raise TimeoutError(f"{app['kind']} save {value}, final cells {pilot.values(env, path)}")


def reject_swap(swap, checkpoint):
    for k in 'AB':
        if type(swap.get(k)) is not int or swap[k] != 0:
            raise ValueError(f'unknown or swapped {k} at {checkpoint}, exclude from memory comparison')


def exercise(out):
    if not __debug__:
        raise RuntimeError('enable assertions')
    for key in ('ZX_BENCH_STATIC_IMAGE', 'ZX_BENCH_BORROW_GUEST', 'ZIRAN_SHARE_IMAGE'):
        os.environ.pop(key, None)
    hashes = pilot.binaries('AB')
    guest = guest_range()
    with tempfile.TemporaryDirectory() as tmp, pilot.server() as (name, conn), ExitStack() as stack:
        def start(kind, index):
            return start_editor(stack, conn, tmp, name, hashes, kind, index)

        producers = {k: start(k, 0) for k in 'AB'}
        live = {k: start(k, 1) for k in 'AB'}
        images = {k: backing(app, hashes, guest) for k, app in live.items()}
        ids = {k: identity(app) for k, app in live.items()}
        provider = spreadsheet_provider(live['A'])
        if spreadsheet_provider(producers['A']) != provider:
            raise RuntimeError('spreadsheet provider changed between launches')
        for k, app in producers.items():
            assert backing(app, hashes, guest) == images[k]
            finish_editor(conn, app)
        if any(app['exe'] != hashes['ziran-ui'] for app in (producers['A'], live['A'])):
            raise RuntimeError('renderer changed at launch, warm the current build first')
        print(json.dumps(dict(hashes=hashes, provider=provider, images=images, ids=ids)), file=out, flush=True)
        reject_swap({k: sample_tree(app)[3] for k, app in live.items()}, 'startup')
        for i in range(1, 241):
            elapsed, prefixes = {}, {}
            for k in ('AB' if i % 2 else 'BA'):
                start = time.monotonic()
                prefixes[k] = edit(conn, live[k], (4000 if k == 'A' else 6000)+i)
                elapsed[k] = round(time.monotonic()-start, 3)
            if i % 20 == 0:
                time.sleep(2)
                for k, app in live.items():
                    assert identity(app) == ids[k] and backing(app, hashes, guest) == images[k]
                    pilot.check(app['env'], app['path'], app['value'])
            resources, dirty, swap, pss, ticks = {}, {}, {}, {}, {}
            for k, app in live.items():
                pid = app['proc'].pid
                resources[k], dirty[k], pss[k], swap[k] = sample_tree(app)
                info = stat(pid)
                ticks[k] = info['user_ticks'] + info['system_ticks']
            print(json.dumps(dict(round=i, resources=resources, swap=swap, seconds=elapsed,
                                  prefixes=prefixes, pss=pss, dirty=dirty, ticks=ticks)), file=out, flush=True)
            reject_swap(swap, f'round {i}')
        if spreadsheet_provider(live['A']) != provider:
            raise RuntimeError('spreadsheet provider changed during editing')
        finish_editor(conn, live['A'])
        save(conn, live['B'], 7777)
        finish_editor(conn, live['B'])
        for app in producers.values():
            pilot.check(app['env'], app['path'], app['value'])
        final = pilot.binaries('AB')
        if final != hashes:
            raise RuntimeError('binary drift during editor run')
        print(json.dumps(dict(closed=True)), file=out)


def report(path):
    with path.open() as stream:
        header, *rows, end = map(json.loads, stream)
    if end != {'closed': True} or [r['round'] for r in rows] != list(range(1, 241)):
        raise ValueError('incomplete sequence')
    if header['ids']['A'] == header['ids']['B'] or header['images']['A'][:2] == header['images']['B'][:2]:
        raise ValueError('expected distinct editors and images')
    extended = any('pss' in row or 'ticks' in row for row in rows)
    has_dirty = any('dirty' in row for row in rows)
    previous = dict.fromkeys('AB', 0)
    for row in rows:
        reject_swap(row['swap'], f"round {row['round']}")
        for k in 'AB':
            values = row['resources'][k]
            if len(values) != 4 or any(type(x) is not int or x <= 0 for x in values):
                raise ValueError(f"invalid sample at round {row['round']}")
            duration = row['seconds'][k]
            if type(duration) not in (float, int) or not math.isfinite(duration) or duration <= 0:
                raise ValueError('invalid edit time')
            if extended:
                pss = row.get('pss', {}).get(k)
                ticks = row.get('ticks', {}).get(k)
                if type(pss) is not int or pss <= 0 or type(ticks) is not int or ticks < previous[k]:
                    raise ValueError('invalid PSS or CPU sample')
                previous[k] = ticks
            if has_dirty:
                dirty = row.get('dirty', {}).get(k)
                if type(dirty) is not int or not 0 <= dirty <= values[-1]:
                    raise ValueError('invalid private dirty sample')
    if extended:
        combined = [row['pss']['A'] + row['pss']['B'] for row in rows]
        print('combined sampled PSS KiB median and maximum', median(combined), max(combined))
    for k in 'AB':
        elapsed = sorted(row['seconds'][k] for row in rows)
        print(k, 'edit and readback seconds median, p95, max',
              median(elapsed), elapsed[math.ceil(.95*len(elapsed))-1], elapsed[-1])
        if extended:
            print(k, 'main process CPU ticks between first and last sample',
                  rows[-1]['ticks'][k] - rows[0]['ticks'][k])
        print(k, header['ids'][k], 'rounds, median descriptors, threads, maps, active private KiB, idle private KiB',
              'and active and idle private dirty KiB' if has_dirty else '')
        for i in range(0, len(rows), 40):
            block = [row['resources'][k] for row in rows[i:i+40]]
            active = [r[-1] for j, r in enumerate(block, 1) if j % 20]
            extra = []
            if has_dirty:
                dirty = [row['dirty'][k] for row in rows[i:i+40]]
                extra = [median(v for j, v in enumerate(dirty, 1) if j % 20), dirty[19], dirty[39]]
            print(i+1, i+40, *list(map(median, zip(*block)))[:3], median(active), block[19][-1], block[39][-1], *extra)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', action='store_true', help='launch editors and create a new ledger')
    parser.add_argument('ledger', type=Path)
    args = parser.parse_args()
    if args.run:
        os.umask(0o077)
        with args.ledger.open('x') as out:
            exercise(out)
    report(args.ledger)
