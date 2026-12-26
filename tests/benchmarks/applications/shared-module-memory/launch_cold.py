"""Release five real Workbook launchers together, each on a private display."""
from contextlib import ExitStack
import json
import os
from pathlib import Path
import select
import sys
import tempfile
import time

from instances import close, documents, enter, measure, pilot
from launch_pairs import fingerprint


def run():
    if not __debug__:
        raise RuntimeError('assertions required')
    os.umask(0o077)
    hashes = fingerprint(pilot.A, 'workbook')
    with tempfile.TemporaryDirectory() as tmp, ExitStack() as stack:
        apps = []
        ready, signal = os.pipe()
        read, write = os.pipe()
        with os.fdopen(read, 'rb'), os.fdopen(write, 'wb'), os.fdopen(ready, 'rb'), os.fdopen(signal, 'wb'):
            for i in range(5):
                name, conn = stack.enter_context(pilot.server())
                env = pilot.profile(Path(tmp)/str(i), name)
                pilot.native_environment(env)
                env['ZIRAN_SHARE_IMAGE'] = '1'
                path = documents.fixture(env, 'A', 17+i)
                previous = {w.id for w in conn.screen().root.query_tree().children}
                command = [sys.executable, '-B', '-c',
                           'import os,sys; fd,s=map(int,sys.argv[1:3]); os.write(s,b"r"); os.close(s); '
                           'os.read(fd,1); os.close(fd); os.execv(sys.argv[3],sys.argv[3:])',
                           str(read), str(signal), pilot.ROOT/'build/ziran-compile', 'run', 'build/workbook.zx', '--', path]
                proc = stack.enter_context(pilot.process(command, env=env, cwd=pilot.A, pass_fds=(read, signal)))
                apps.append(dict(conn=conn, env=env, path=path, proc=proc, previous=previous))
            for app in apps:
                if not select.select([ready], [], [], 10)[0] or os.read(ready, 1) != b'r':
                    raise TimeoutError('launcher barrier')
            start = time.monotonic()
        for app in apps:
            app['start'] = start
            pilot.opened(app['conn'], app, app['previous'])
            assert pilot.digest(Path('/proc')/str(app['proc'].pid)/'exe') == hashes['ziran-ui']
        time.sleep(1)
        rows = measure(apps)
        images = {tuple(f) for r in rows for f in r['images']}
        assert len(images) == 1, images
        for i, app in enumerate(apps):
            enter(app['conn'], app, 701+i)
            time.sleep(.5)
            documents.check(app['env'], app['path'], 701+i)
            close(app['conn'], app)
        for i, app in enumerate(apps):
            documents.check(app['env'], app['path'], 701+i)
        assert hashes == fingerprint(pilot.A, 'workbook')
        print(json.dumps(dict(hashes=hashes, samples=rows, values=list(range(701, 706)))))


if __name__ == '__main__':
    run()
