"""Linux correctness checks with disposable documents and the default loader."""
from contextlib import ExitStack
import csv
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

import baseline_pilot as pilot


def require_alive(app):
    status = app['proc'].poll()
    if status is not None:
        raise RuntimeError(f'editor exited with {status}')


def focus_editor(conn, app):
    deadline = time.monotonic() + 8
    while True:
        require_alive(app)
        pilot.focus(conn, app['window'])
        if conn.get_input_focus().focus == app['window']:
            return
        if time.monotonic() >= deadline:
            raise TimeoutError('editor did not receive focus')
        time.sleep(.02)


def open_editor(stack, conn, env, kind, path):
    app, previous = pilot.launch(stack, conn, env, kind, path)
    pilot.opened(conn, app, previous)
    time.sleep(1)
    if kind == 'B':
        focus_editor(conn, app)
        pilot.keys(env, 'Tab', 'Tab')
    return app


def close(conn, app):
    pilot.close(conn, app['window'], app['proc'])


def enter(conn, app, value, *moves):
    focus_editor(conn, app)
    keys = ['ctrl+Home', *moves, *str(value), 'Return', 'ctrl+s']
    subprocess.run(['xdotool', 'key', '--delay', '30', *keys], env=app['env'],
                   check=True, timeout=8)


def csv_roundtrip(stack, conn, profiles):
    env = profiles['A']
    path = Path(env['HOME']) / 'table.csv'
    rows = [['17', 'π, standalone', 'quoted "value"'], ['42', 'second', 'end']]
    with path.open('w', newline='') as stream:
        csv.writer(stream).writerows(rows)
    guest = open_editor(stack, conn, profiles['B'], 'B', pilot.fixture(profiles['B'], 'B', 29))
    for row, value, moves in [(0, 51, ()), (1, 63, ('Down',))]:
        app = open_editor(stack, conn, env, 'A', path)
        enter(conn, app, value, *moves)
        time.sleep(.5)
        close(conn, app)
        rows[row][0] = str(value)
        with path.open(newline='') as stream:
            actual = list(csv.reader(stream))
        if actual != rows:
            raise ValueError(f'CSV mismatch {actual[:2]}')
        pilot.check(guest['env'], guest['path'], 29)
    close(conn, guest)
    print('CSV save, reopen and second save passed with independent guest', flush=True)


def sample_tree(app):
    """Read each process once so private, dirty, PSS and swap describe the same pages.

    A transient child can exit between tree enumeration and its reads, so a
    vanished child restarts the whole sample; a vanished editor is a real
    failure.
    """
    return retry_sample([app], lambda: read_tree(app))


def retry_sample(apps, read, *, during_exec=False):
    transient = (ProcessLookupError, FileNotFoundError)
    if during_exec:
        # /proc access can briefly be denied across compiler exec.
        transient += (PermissionError,)
    for attempt in range(4):
        for app in apps:
            require_alive(app)
        try:
            result = read()
        except transient:
            for app in apps:
                require_alive(app)
            if attempt == 3:
                raise
            time.sleep(.05)
        else:
            for app in apps:
                require_alive(app)
            return result
    raise AssertionError('unreachable')


def read_tree(app):
    fds = threads = maps = private = dirty = pss = swap = 0
    try:
        for pid in pilot.tree(app['proc'].pid):
            root = Path('/proc') / str(pid)
            fds += len(list((root / 'fd').iterdir()))
            threads += len(list((root / 'task').iterdir()))
            maps += len((root / 'maps').read_text().splitlines())
            memory = pilot.rollup(pid)
            private += memory['Private_Clean'] + memory['Private_Dirty']
            dirty += memory['Private_Dirty']
            pss += memory['Pss']
            swap += memory['SwapPss']
    except (ProcessLookupError, FileNotFoundError):
        if swap:
            raise RuntimeError('swap in interrupted editor sample')
        raise
    return (fds, threads, maps, private), dirty, pss, swap


def sample(app):
    return sample_tree(app)[0]


def sustained(stack, conn, profiles):
    apps = {}
    for kind, seed in [('A', 17), ('B', 29)]:
        env = profiles[kind]
        apps[kind] = open_editor(stack, conn, env, kind, pilot.fixture(env, kind, seed))
    print('round,editor,fds,threads,mappings,private_kib', flush=True)
    for i in range(100):
        for kind in ('AB' if i % 2 == 0 else 'BA'):
            app = apps[kind]
            value = (100 if kind == 'A' else 500) + i
            before = app['path'].stat().st_ino
            enter(conn, app, value)
            deadline = time.monotonic() + 5
            while app['path'].stat().st_ino == before:
                if time.monotonic() > deadline:
                    raise TimeoutError(f'{kind} did not save at round {i+1}')
                time.sleep(.02)
            pilot.check(app['env'], app['path'], value)
        for kind, app in apps.items():
            print(i + 1, kind, *sample(app), sep=',', flush=True)
    for kind, app in apps.items():
        close(conn, app)
        pilot.check(app['env'], app['path'], 199 if kind == 'A' else 599)
    print('100 edits and verified saves per editor passed', flush=True)


if __name__ == '__main__':
    os.umask(0o077)
    os.environ.pop('ZX_BENCH_BORROW_GUEST', None)
    for case in sys.argv[1:] or ['csv', 'sustained']:
        with tempfile.TemporaryDirectory() as tmp, pilot.server() as (name, conn), ExitStack() as stack:
            profiles = {k: pilot.profile(Path(tmp)/k, name) for k in 'AB'}
            {'csv': csv_roundtrip, 'sustained': sustained}[case](stack, conn, profiles)
