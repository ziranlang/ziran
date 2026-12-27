"""Measure simultaneous Linux desktop instances on a disposable X server."""
from contextlib import ExitStack
import json
import os
from pathlib import Path
import sys
import tempfile
import time

import baseline_pilot as pilot
from baseline_proc import mappings, rollup, tree
import documents
from editor_stress import enter, close


class MissingImage(RuntimeError):
    def __init__(self, pid):
        super().__init__('missing launcher image')
        self.pid = pid


def measure(apps):
    seen = set()
    rows = []
    for app in apps:
        if app['proc'].poll() is not None:
            raise RuntimeError('instance exited')
        private = pss = rss = image_pss = 0
        images = set()
        for pid in tree(app['proc'].pid):
            if pid in seen:
                raise RuntimeError('overlapping process trees')
            seen.add(pid)
            memory = rollup(pid)
            if memory['SwapPss']:
                raise RuntimeError('swapped sample')
            private += memory['Private_Clean'] + memory['Private_Dirty']
            pss += memory['Pss']
            rss += memory['Rss']
            for (name, dev, inode, _, _), region in mappings(pid)[0].items():
                if 'memfd:ziran-image' in name:
                    images.add((dev, inode))
                    image_pss += region['Pss']
        if not images:
            raise MissingImage(app['proc'].pid)
        rows.append(dict(pid=app['proc'].pid, pss=pss, private=private, rss=rss,
                         image_pss=image_pss, images=sorted(images)))
    return rows


def launch(stack, conn, env, kind, index):
    pilot.native_environment(env)
    folder = pilot.A if kind == 'workbook' else pilot.ROOT.parents[1] / 'waozi/breeze'
    command = [pilot.ROOT/'build/ziran-compile', 'run', f'build/{kind}.zx']
    path = None
    if kind == 'workbook':
        path = documents.fixture(env, 'A', 17 + index)
        command.extend(['--', path])
    previous = {w.id for w in conn.screen().root.query_tree().children}
    app = dict(start=time.monotonic(), env=env, path=path,
               proc=stack.enter_context(pilot.process(command, env=env, cwd=folder)))
    pilot.opened(conn, app, previous)
    time.sleep(1)
    if kind == 'workbook':
        app['value'] = 101 + index
        enter(conn, app, app['value'])
        time.sleep(.5)
        documents.check(env, app['path'], app['value'])
    return app


def trial(kind):
    image = pilot.IMAGES[0] if kind == 'workbook' else pilot.ROOT.parents[1]/'waozi/breeze/build/breeze.zx'
    files = [image, pilot.ROOT/'build/ziran-ui', pilot.ROOT/'build/ziran-compile']
    hashes = {p.name: pilot.digest(p) for p in files}
    samples = {}
    with tempfile.TemporaryDirectory() as tmp, pilot.server() as (name, conn), ExitStack() as stack:
        apps = []
        for i in range(4):
            env = pilot.profile(Path(tmp)/str(i), name)
            apps.append(launch(stack, conn, env, kind, i))
            exe = Path('/proc') / str(apps[-1]['proc'].pid) / 'exe'
            if pilot.digest(exe) != hashes['ziran-ui']:
                raise RuntimeError('renderer changed during launch')
            if len(apps) in (1, 2, 4):
                time.sleep(2)
                samples[len(apps)] = measure(apps)
                print(kind, len(apps), sum(r['pss'] for r in samples[len(apps)]), 'KiB', file=sys.stderr)
        for app in reversed(apps):
            close(conn, app)
            if kind == 'workbook':
                documents.check(app['env'], app['path'], app['value'])
    if hashes != {p.name: pilot.digest(p) for p in files}:
        raise RuntimeError('build changed during trial')
    return dict(app=kind, hashes=hashes, samples=samples)


if __name__ == '__main__':
    if not __debug__ or len(sys.argv) != 3 or sys.argv[1] not in ('workbook', 'breeze'):
        raise SystemExit('python3 -B instances.py workbook|breeze OUTPUT_DIRECTORY')
    os.umask(0o077)
    os.environ.pop('ZX_BENCH_BORROW_GUEST', None)
    kind = sys.argv[1]
    output = Path(sys.argv[2]) / f'{kind}-instances.jsonl'
    output.parent.mkdir(parents=True, exist_ok=True)
    result = trial(kind)
    with output.open('a') as stream:
        print(json.dumps(result), file=stream)
