"""Interrupt ordinary Linux saves after staging starts, before replacement."""
from contextlib import ExitStack
import ctypes
import os
from pathlib import Path
import select
import signal
import tempfile
import time

import baseline_pilot as pilot
from editor_stress import close, enter, open_editor


def interrupt(conn, app):
    path, proc = app['path'], app['proc']
    original = path.read_bytes()
    pilot.focus(conn, app['window'])
    pilot.keys(app['env'], 'ctrl+Home', '8', '7', 'Return')
    libc = ctypes.CDLL(None, use_errno=True)
    fd = libc.inotify_init1(os.O_CLOEXEC)
    if fd < 0:
        raise OSError(ctypes.get_errno(), 'inotify_init1')
    try:
        if libc.inotify_add_watch(fd, os.fsencode(path.parent), 0x100) < 0:  # IN_CREATE
            raise OSError(ctypes.get_errno(), 'inotify_add_watch')
        with pilot.process(['xdotool', 'key', 'ctrl+s'], env=app['env']) as keys:
            if not select.select([fd], [], [], 8)[0]:
                raise TimeoutError('no staging file created')
            # launch() creates a dedicated session for this disposable editor.
            os.killpg(proc.pid, signal.SIGKILL)
            created = os.fsdecode(os.read(fd, 4096)[16:].split(b'\0', 1)[0])
            proc.wait(timeout=5)
            keys.wait(timeout=5)
    finally:
        os.close(fd)
    # libgsf creates its own staging file for non-private saves.
    staged = path.parent / created
    if not created.startswith(('.gsf-save-', path.name + '.tmp-')):
        raise RuntimeError('unexpected save event ' + created)
    if not staged.is_file() or path.read_bytes() != original:
        raise RuntimeError('missed pre-rename window or original changed')
    print(path.name, 'original intact, staging bytes', staged.stat().st_size, flush=True)


def save(conn, app, value):
    inode = app['path'].stat().st_ino
    enter(conn, app, value)
    deadline = time.monotonic() + 5
    while app['path'].stat().st_ino == inode:
        if time.monotonic() > deadline:
            raise TimeoutError('save after interruption')
        time.sleep(.02)
    pilot.check(app['env'], app['path'], value)


def exercise(victim, survivor):
    with tempfile.TemporaryDirectory() as tmp, pilot.server() as (name, conn), ExitStack() as stack:
        apps = {}
        for kind, seed in [(survivor, 17), (victim, 29)]:
            env = pilot.profile(Path(tmp)/kind, name)
            apps[kind] = open_editor(stack, conn, env, kind, pilot.fixture(env, kind, seed))
        lost, live = apps[victim], apps[survivor]
        interrupt(conn, lost)
        pilot.check(lost['env'], lost['path'], 29)
        pilot.check(live['env'], live['path'], 17)
        save(conn, live, 41)
        reopened = open_editor(stack, conn, lost['env'], victim, lost['path'])
        save(conn, reopened, 63)
        close(conn, reopened)
        close(conn, live)
        pilot.check(lost['env'], lost['path'], 63)
        pilot.check(live['env'], live['path'], 41)
        print(victim, 'interrupted, survivor and reopened saves passed', flush=True)


if __name__ == '__main__':
    os.umask(0o077)
    os.environ.pop('ZX_BENCH_BORROW_GUEST', None)
    for order in ('AB', 'BA'):
        exercise(*order)
