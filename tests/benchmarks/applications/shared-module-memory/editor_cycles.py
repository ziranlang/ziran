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
from editor_stress import close, enter, sample
from isolation import SEALS


def guest_range(executable=pilot.HOST):
    guest = pilot.IMAGES[-1].read_bytes()
    with executable.open('rb') as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as host:
        offset = host.find(guest)
        if offset < 0 or host.find(guest, offset + 1) >= 0:
            raise ValueError('expected one complete guest in Werkzeug')
    return offset, offset + len(guest)


def spreadsheet_provider(app):
    """Identify the actual standalone adapter, which is outside the ZX and UI binaries."""
    cache = (Path(app['env']['XDG_CACHE_HOME'])/'ziran/native').resolve()
    maps = Path('/proc')/str(app['proc'].pid)/'maps'
    found = []
    for line in maps.read_text().splitlines():
        _, perms, _, dev, inode, *paths = line.split(maxsplit=5)
        if 'x' not in perms or not paths:
            continue
        path = Path(paths[0])
        if path.parent != cache or path.suffix != '.so':
            continue
        with path.open('rb') as stream:
            st = os.fstat(stream.fileno())
            device = tuple(int(x, 16) for x in dev.split(':'))
            if int(inode) != st.st_ino or device != (os.major(st.st_dev), os.minor(st.st_dev)):
                raise RuntimeError('standalone native provider was replaced')
            with mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
                if data.find(b'sheet_object_graph_get_gog\0') >= 0 and data.find(b'workbook_recalc_all\0') >= 0:
                    found.append(dict(key=path.stem, sha256=hashlib.sha256(data).hexdigest()))
    if len(found) != 1:
        raise RuntimeError(f'expected one standalone spreadsheet provider, found {len(found)}')
    return found[0]


def backing(app, hashes, guest):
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
            for fd in (root/'fd').iterdir():
                if os.readlink(fd) != path[0]:
                    continue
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
    raise RuntimeError('missing image mapping')


def check_replacement(app, before, value, timeout=8):
    deadline = time.monotonic() + timeout
    while app['path'].stat().st_ino == before:
        if time.monotonic() > deadline:
            raise TimeoutError(f"{app['kind']} save of {value}, exit={app['proc'].poll()}")
        time.sleep(.02)
    pilot.check(app['env'], app['path'], value)
    app['value'] = value


def save(conn, app, value):
    before = app['path'].stat().st_ino
    enter(conn, app, value)
    check_replacement(app, before, value)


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
