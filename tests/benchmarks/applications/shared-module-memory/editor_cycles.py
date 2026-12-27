"""Exercise Linux image sharing while rotating disposable Workbook editors."""
from contextlib import ExitStack
import fcntl
import hashlib
import json
import mmap
import os
from pathlib import Path
import sys
import tempfile
import time

import baseline_pilot as pilot
from editor_stress import close, enter, focus_editor, require_alive, sample
from isolation import SEALS


def guest_range(executable=pilot.HOST):
    guest = pilot.IMAGES[-1].read_bytes()
    with executable.open('rb') as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as host:
        offset = host.find(guest)
        if offset < 0 or host.find(guest, offset + 1) >= 0:
            raise ValueError('expected one complete guest in Werkzeug')
    return offset, offset + len(guest)


def image_fds(root, target):
    for fd in (root/'fd').iterdir():
        try:
            if os.readlink(fd) == target:
                yield fd
        except FileNotFoundError:
            # An unrelated descriptor may close during enumeration.
            continue


def spreadsheet_provider(app):
    """Identify the actual standalone adapter.

    The shared Spreadsheet engine lives inside the ZX image, so the adapter
    is the image backing itself: a sealed memfd when the launch opts in, a
    private workbook image file otherwise. Digest the mapped contents and
    refuse ambiguity or a replaced file.
    """
    root = Path('/proc')/str(app['proc'].pid)
    found = set()
    for line in (root/'maps').read_text().splitlines():
        _, _, offset, dev, inode, *paths = line.split(maxsplit=5)
        if not paths:
            continue
        target = paths[0]
        if target == '/memfd:ziran-image (deleted)':
            if int(offset, 16):
                continue
            data = None
            for fd in image_fds(root, target):
                with fd.open('rb') as stream:
                    st = os.fstat(stream.fileno())
                    if st.st_ino != int(inode):
                        continue
                    if fcntl.fcntl(stream, fcntl.F_GET_SEALS) & SEALS != SEALS:
                        raise RuntimeError('standalone image lost its seals')
                    data = stream.read()
                    break
            if data is None:
                continue
        else:
            path = Path(target)
            if path.name != 'workbook.zx':
                continue
            st = os.stat(target)
            device = tuple(int(x, 16) for x in dev.split(':'))
            if int(inode) != st.st_ino or device != (os.major(st.st_dev), os.minor(st.st_dev)):
                raise RuntimeError('standalone image was replaced')
            with path.open('rb') as stream:
                data = stream.read()
        found.add(hashlib.sha256(data).hexdigest())
    if len(found) != 1:
        raise RuntimeError(f'expected one standalone spreadsheet image, found {len(found)}')
    return dict(image=found.pop())


def backing(app, hashes, guest):
    deadline = time.monotonic() + 8
    while True:
        require_alive(app)
        region = read_backing(app, hashes, guest)
        if region is not None:
            app['mapping_seen'] = True
            return region
        if app.get('mapping_seen') or time.monotonic() >= deadline:
            raise RuntimeError('missing image mapping')
        time.sleep(.05)


def read_backing(app, hashes, guest):
    root = Path('/proc') / str(app['proc'].pid)
    standalone = app['kind'] == 'A'
    if pilot.digest(root/'exe') != app['exe']:
        raise RuntimeError('unexpected executable')
    for line in (root/'maps').read_text().splitlines():
        bounds, perms, offset, dev, inode, *path = line.split(maxsplit=5)
        start, end = [int(x, 16) for x in bounds.split('-')]
        offset = int(offset, 16)
        if standalone:
            if path != ['/memfd:ziran-image (deleted)']:
                continue
            assert offset == 0 and end-start >= pilot.IMAGES[0].stat().st_size
            for fd in image_fds(root, path[0]):
                with fd.open('rb') as stream:
                    st = os.fstat(stream.fileno())
                    if st.st_ino != int(inode):
                        continue
                    assert fcntl.fcntl(stream, fcntl.F_GET_SEALS) & SEALS == SEALS
                    assert pilot.sha(stream.read()) == hashes['workbook.zx']
                    break
            else:
                raise RuntimeError('no retained sealed image')
        elif (path != [str(pilot.HOST)] or offset > guest[0] or
              offset + end-start < guest[1]):
            continue
        else:
            st = pilot.HOST.stat()
        assert perms == 'r--p' and int(inode) == st.st_ino
        assert tuple(int(x, 16) for x in dev.split(':')) == (os.major(st.st_dev), os.minor(st.st_dev))
        return dev, int(inode), offset
    return None


def wait_replacement(app, previous, timeout=30, interval=.02):
    deadline = time.monotonic() + timeout
    while True:
        require_alive(app)
        if not os.path.samestat(previous, app['path'].stat()):
            return
        if time.monotonic() >= deadline:
            raise TimeoutError(f"no replacement of {app['path']}")
        time.sleep(interval)


def check_replacement(app, before, value, timeout=30):
    wait_replacement(app, before, timeout)
    pilot.check(app['env'], app['path'], value)
    app['value'] = value


def save(conn, app, value):
    with app['path'].open('rb') as old:
        enter(conn, app, value)
        check_replacement(app, os.fstat(old.fileno()), value)


def start_editor(stack, conn, tmp, name, hashes, kind, i):
    env = pilot.profile(Path(tmp)/f'{kind}{i}', name)
    path = pilot.fixture(env, kind, 17+i)
    if kind == 'A':
        pilot.native_environment(env)
        env['ZIRAN_SHARE_IMAGE'] = '1'
        cmd = [pilot.ROOT/'build/ziran-compile', 'run', 'build/workbook.zx', '--', path]
    else:
        cmd = [pilot.HOST, '--app', 'workbook']
    previous = {w.id for w in conn.screen().root.query_tree().children}
    app = dict(kind=kind, path=path, env=env, start=time.monotonic(),
               proc=stack.enter_context(pilot.process(cmd, env=env, cwd=pilot.A if kind == 'A' else pilot.B)))
    pilot.opened(conn, app, previous)
    app['exe'] = pilot.digest(Path('/proc')/str(app['proc'].pid)/'exe')
    expected = pilot.digest(pilot.ROOT/'build/ziran-ui') if kind == 'A' else hashes['werk']
    if app['exe'] != expected:
        raise RuntimeError('unexpected executable at launch')
    time.sleep(1)
    if kind == 'B':
        focus_editor(conn, app)
        pilot.keys(env, 'Tab', 'Tab')
    save(conn, app, 1000+i if kind == 'A' else 2000+i)
    return app


def finish_editor(conn, app):
    close(conn, app)
    pilot.check(app['env'], app['path'], app['value'])


def run(out, cycles):
    if not __debug__ or cycles < 2:
        raise ValueError('enable assertions and run at least two cycles')
    os.umask(0o077)
    for key in ('ZX_BENCH_STATIC_IMAGE', 'ZX_BENCH_BORROW_GUEST', 'ZIRAN_SHARE_IMAGE'):
        os.environ.pop(key, None)
    hashes = pilot.binaries('AB')
    guest = guest_range()
    assert hashes['workbook.zx'] != hashes['workbook.zx.bin']
    with tempfile.TemporaryDirectory() as tmp, pilot.server() as (name, conn), ExitStack() as stack:
        def start(kind, i):
            return start_editor(stack, conn, tmp, name, hashes, kind, i)

        live = {k: start(k, 0) for k in 'AB'}
        hashes['ziran-ui'] = live['A']['exe']
        images = {k: backing(a, hashes, guest) for k, a in live.items()}
        assert images['A'][:2] != images['B'][:2]
        print(json.dumps(dict(hashes=hashes, images=images, guest=guest, cycles=cycles)), file=out, flush=True)
        for i in range(1, cycles+1):
            kind = 'AB'[(i-1) % 2]
            new = start(kind, i)
            assert backing(new, hashes, guest) == images[kind]
            renderer = new['exe'] if kind == 'A' else live['A']['exe']
            rotate = (i-1) % 4 < 2
            if rotate:
                new, live[kind] = live[kind], new
            finish_editor(conn, new)
            save(conn, live[kind], 3000+i)
            for k, app in live.items():
                assert backing(app, hashes, guest) == images[k]
                pilot.check(app['env'], app['path'], app['value'])
            changes = {}
            if renderer != hashes['ziran-ui']:
                changes['ziran-ui'] = renderer
            driver = pilot.digest(pilot.ROOT/'build/ziran-compile')
            if driver != hashes['ziran-compile']:
                changes['ziran-compile'] = driver
            hashes.update(changes)
            print(json.dumps(dict(cycle=i, editor=kind, replaced=rotate, changes=changes,
                                  resources={k: sample(a) for k, a in live.items()})), file=out, flush=True)
        finish_editor(conn, live['B'])
        save(conn, live['A'], 4321)
        finish_editor(conn, live['A'])
        final = pilot.binaries('AB')
        for key in ('workbook.zx', 'werk', 'workbook.zx.bin'):
            assert hashes[key] == final[key]
        print(json.dumps(dict(closed=True)), file=out)


if __name__ == '__main__':
    with Path(sys.argv[1]).open('x') as output:
        run(output, int(sys.argv[2]))
