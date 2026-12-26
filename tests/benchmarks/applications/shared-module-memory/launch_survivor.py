"""Verify rollback and producer loss during real Workbook saves on a private display."""
from contextlib import ExitStack
import json
import os
from pathlib import Path
import signal
import tempfile
import time

from instances import launch, measure, close, documents, enter, pilot
from launch_pairs import fingerprint


def run():
    if not __debug__:
        raise RuntimeError('assertions required')
    os.umask(0o077)
    os.environ.pop('ZIRAN_SHARE_IMAGE', None)
    hashes = fingerprint(pilot.A, 'workbook')
    with tempfile.TemporaryDirectory() as tmp, pilot.server() as (name, conn), ExitStack() as stack:
        def start(index, share):
            env = pilot.profile(Path(tmp)/str(index), name)
            if share:
                env['ZIRAN_SHARE_IMAGE'] = '1'
            app = launch(stack, conn, env, 'workbook', index)
            if pilot.digest(Path('/proc')/str(app['proc'].pid)/'exe') != hashes['ziran-ui']:
                raise RuntimeError('renderer changed')
            return app

        def image(app):
            [row] = measure([app])
            [backing] = row['images']
            return backing

        def edit(app, value):
            enter(conn, app, value)
            time.sleep(.5)
            documents.check(app['env'], app['path'], value)
            app['value'] = value

        first, survivor = start(0, True), start(1, True)
        original = image(first)
        assert image(survivor) == original, (image(survivor), original)
        first['proc'].kill()
        assert first['proc'].wait(timeout=5) == -signal.SIGKILL
        edit(survivor, 215)
        later = start(2, True)
        assert image(later) == original
        private = start(3, False)
        fallback = image(private)
        assert fallback != original
        close(conn, survivor)
        edit(later, 321)
        assert image(later) == original
        close(conn, later)
        edit(private, 432)
        assert image(private) == fallback
        close(conn, private)
        for app in (first, survivor, later, private):
            documents.check(app['env'], app['path'], app['value'])
        assert hashes == fingerprint(pilot.A, 'workbook')
        print(json.dumps(dict(hashes=hashes, original=original, private=fallback,
                              verified=[a['value'] for a in (first, survivor, later, private)])))


if __name__ == '__main__':
    run()
