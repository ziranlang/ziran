"""Linux native host experiment. Measure real, independent Werkzeug documents."""
from contextlib import ExitStack
import json
import mmap
import os
from pathlib import Path
import random
import sys
import tempfile
import time

import baseline_pilot as pilot
from baseline_proc import sample, tree
from editor_stress import close, enter

SWITCH = 'ZX_BENCH_STATIC_IMAGE'


class UnstableSample(Exception):
    pass


def snapshot(app):
    pid = app['proc'].pid
    if list(tree(pid)) != [pid]:
        raise RuntimeError('unexpected helper process')
    for attempt in range(3):
        info, rows = sample(pid)
        total = rows[0]
        if total['SwapPss']:
            raise UnstableSample(f"swap {total['SwapPss']} KiB")
        if not total['outside']:
            break
    else:
        raise UnstableSample(str(total['outside']))
    images = [r for r in rows if r['category'] == 'werk' and r['perms'] == 'r--p']
    if not images or any(r['inode'] != pilot.HOST.stat().st_ino for r in images):
        raise RuntimeError('host identity changed')
    return dict(retries=attempt, pid=pid, start=info['start_ticks'], frame_ms=app['frame_ms'],
                ticks=info['user_ticks'] + info['system_ticks'],
                pss=total['Pss'], dirty=total['Private_Dirty'],
                shared=total['Shared_Clean'], anonymous=total['Anonymous'],
                image_shared=sum(r['Shared_Clean'] for r in images),
                image_pss=sum(r['Pss'] for r in images), inode=images[0]['inode'])


def run(mode, count):
    checkpoints = {}
    with tempfile.TemporaryDirectory() as tmp, pilot.server() as (name, conn), ExitStack() as stack:
        apps = []
        for i in range(count):
            env = pilot.profile(Path(tmp)/str(i), name)
            if mode == 'static':
                env[SWITCH] = '1'
            path = pilot.fixture(env, 'B', 17+i)
            app, previous = pilot.launch(stack, conn, env, 'B', path)
            pilot.opened(conn, app, previous)
            apps.append(app)
            time.sleep(1)
            pilot.keys(env, 'Tab', 'Tab')
            before = path.stat().st_ino
            enter(conn, app, 41+i)
            deadline = time.monotonic() + 5
            while path.stat().st_ino == before:
                if time.monotonic() > deadline:
                    raise TimeoutError('save')
                time.sleep(.02)
            pilot.check(env, path, 41+i)
            if len(apps) in (1, 2, 4):
                time.sleep(1)
                checkpoints[str(len(apps))] = [snapshot(a) for a in apps]
        for i, app in reversed(list(enumerate(apps))):
            close(conn, app)
            pilot.check(app['env'], app['path'], 41+i)
    return checkpoints


def main(path, pairs):
    os.umask(0o077)
    os.environ.pop(SWITCH, None)
    os.environ.pop('ZX_BENCH_BORROW_GUEST', None)
    with pilot.HOST.open('rb') as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as host:
        if (host.find(SWITCH.encode()) >= 0) != bool(pairs):
            raise RuntimeError('use selector build for pairs and final build for smoke')
    fingerprint = pilot.digest(pilot.HOST)
    order = [i % 2 for i in range(pairs)]
    random.Random(28467).shuffle(order)
    with path.open('x') as out:
        for i, reverse in enumerate(order or [0]):
            modes = ['copy', 'static'][::-1 if reverse else 1] if pairs else ['final']
            for attempt in range(3):
                for mode in modes:
                    row = dict(pair=i, attempt=attempt, mode=mode, sha256=fingerprint)
                    try:
                        row['rows'] = run(mode, 4)
                    except UnstableSample as exc:
                        row['reject'] = str(exc)
                    if pilot.digest(pilot.HOST) != fingerprint:
                        raise RuntimeError('host changed')
                    print(json.dumps(row), file=out, flush=True)
                    if 'reject' in row:
                        print(i, mode, row['reject'], flush=True)
                        break
                    print(i, mode, [sum(a['pss'] for a in group)
                                    for group in row['rows'].values()], flush=True)
                else:
                    break
            else:
                raise RuntimeError('repeated unstable samples')


if __name__ == '__main__':
    main(Path(sys.argv[1]), int(sys.argv[2]))
