"""Follow the same two Linux editor processes through repeated saves and idle periods."""
from contextlib import ExitStack
import argparse
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

from baseline_proc import stat
from editor_cycles import (backing, check_replacement, finish_editor, guest_range,
                           pilot, sample, save, start_editor)


def identity(app):
    pid = app['proc'].pid
    return pid, stat(pid)['start_ticks']


def edit(conn, app, value):
    pilot.focus(conn, app['window'])
    env, path = app['env'], app['path']
    keys = ['ctrl+Home', *str(value)]
    if value == 6165:
        with path.open('rb') as old:
            pilot.keys(env, 'ctrl+Home', '6', '1', '6')
            check_replacement(app, os.fstat(old.fileno()).st_ino, 616, timeout=30)
        keys = ['5']
    # Pin every observed generation until the edit completes. An autosave
    # followed by Ctrl+S can otherwise recycle the original inode.
    with ExitStack() as files:
        old = files.enter_context(path.open('rb'))
        subprocess.run(['xdotool', 'key', '--delay', '30', *keys, 'Return', 'ctrl+s'],
                       env=env, check=True, timeout=30)
        deadline = time.monotonic()+30
        prefixes = []
        while time.monotonic() < deadline:
            if os.path.samestat(os.fstat(old.fileno()), path.stat()):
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
        for k, app in producers.items():
            assert backing(app, hashes, guest) == images[k]
            finish_editor(conn, app)
        hashes['ziran-ui'] = live['A']['exe']
        print(json.dumps(dict(hashes=hashes, images=images, ids=ids)), file=out, flush=True)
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
            resources = {k: sample(a) for k, a in live.items()}
            swap = {k: pilot.rollup(a['proc'].pid)['SwapPss'] for k, a in live.items()}
            print(json.dumps(dict(round=i, resources=resources, swap=swap, seconds=elapsed, prefixes=prefixes)), file=out, flush=True)
        finish_editor(conn, live['A'])
        save(conn, live['B'], 7777)
        finish_editor(conn, live['B'])
        for app in producers.values():
            pilot.check(app['env'], app['path'], app['value'])
        final = pilot.binaries('AB')
        assert all(final[k] == hashes[k] for k in ('workbook.zx', 'werk', 'workbook.zx.bin'))
        print(json.dumps(dict(closed=True)), file=out)


def report(path):
    with path.open() as stream:
        header, *rows, end = map(json.loads, stream)
    if end != {'closed': True} or [r['round'] for r in rows] != list(range(1, 241)):
        raise ValueError('incomplete sequence')
    if header['ids']['A'] == header['ids']['B'] or header['images']['A'][:2] == header['images']['B'][:2]:
        raise ValueError('expected distinct editors and images')
    for row in rows:
        for k in 'AB':
            values = row['resources'][k]
            if len(values) != 4 or any(type(x) is not int or x <= 0 for x in values):
                raise ValueError(f"invalid sample at round {row['round']}")
            if row['swap'][k]:
                raise ValueError(f"swapped {k} at round {row['round']}, exclude from memory comparison")
    for k in 'AB':
        print('max edit and readback seconds', max(row['seconds'][k] for row in rows))
        print(k, header['ids'][k], 'rounds, median descriptors, threads, maps, private KiB, idle private KiB')
        for i in range(0, len(rows), 40):
            block = [row['resources'][k] for row in rows[i:i+40]]
            print(i+1, i+40, *map(median, zip(*block)), block[19][-1], block[39][-1])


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
