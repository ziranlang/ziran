"""Check two independent chart documents through real Linux saves and relaunch."""
from contextlib import ExitStack
import json
import os
from pathlib import Path
import sys
import tempfile
import time

from chart_import import chart_fixture, check_chart
import document_check
from editor_cycles import backing, guest_range, pilot, spreadsheet_provider
from editor_stress import close, enter, open_editor


def run(order):
    if not __debug__ or order not in ('AA', 'AB', 'BA'):
        raise ValueError('enable assertions and use AA, AB or BA')
    os.umask(0o077)
    for key in ('ZX_BENCH_STATIC_IMAGE', 'ZX_BENCH_BORROW_GUEST', 'ZIRAN_SHARE_IMAGE'):
        os.environ.pop(key, None)
    hashes = pilot.binaries(order)
    guest = guest_range() if 'B' in order else None
    with tempfile.TemporaryDirectory() as tmp, pilot.server() as (name, conn), ExitStack() as stack:
        profiles = [pilot.profile(Path(tmp)/marker, name) for marker in ('alpha', 'beta')]
        values = [17, 29]
        paths = [chart_fixture(profiles[i], kind, values[i]) for i, kind in enumerate(order)]

        provider = None

        def launch(i):
            nonlocal provider
            kind, env = order[i], profiles[i]
            if kind == 'A':
                env['ZIRAN_SHARE_IMAGE'] = '1'
            app = open_editor(stack, conn, env, kind, paths[i])
            app['kind'] = kind
            app['exe'] = hashes['ziran-ui' if kind == 'A' else 'werk']
            app['image'] = backing(app, hashes, guest)
            if kind == 'A':
                current = spreadsheet_provider(app)
                if provider is not None and current != provider:
                    raise RuntimeError('spreadsheet provider changed on launch')
                provider = current
            return app

        def verify(i):
            check_chart(paths[i])
            document_check.check(profiles[i], paths[i], values[i], Path(profiles[1-i]['HOME']).name)

        def save(i, value):
            other = pilot.digest(paths[1-i])
            with paths[i].open('rb') as previous:
                enter(conn, live[i], value)
                deadline = time.monotonic() + 10
                while os.path.samestat(os.fstat(previous.fileno()), paths[i].stat()):
                    if time.monotonic() > deadline:
                        raise TimeoutError('no replacement')
                    time.sleep(.02)
            values[i] = value
            verify(i)
            assert pilot.digest(paths[1-i]) == other, 'peer file changed'

        live = [launch(0), launch(1)]
        images = [app['image'] for app in live]
        assert (images[0][:2] == images[1][:2]) == (order == 'AA')
        save(0, 41)
        save(1, 53)
        for i in (0, 1):
            close(conn, live[i])
            verify(i)
            live[i] = launch(i)
            assert live[i]['image'] == images[i] or order != 'AA'
            save(i, 67 + i)
        for i in (1, 0):
            close(conn, live[i])
            verify(i)
        assert pilot.binaries(order) == hashes, 'changed inputs'
        print(json.dumps(dict(order=order, hashes=hashes, provider=provider, images=images, values=values)))


if __name__ == '__main__':
    run(sys.argv[1])
