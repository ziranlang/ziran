"""Check Werkzeug's guest document broker while a standalone file is open and after exit."""
from contextlib import ExitStack
import json
import os
from pathlib import Path
import tempfile
import time

from editor_cycles import backing, finish_editor, guest_range, pilot, save, start_editor


def run():
    if not __debug__:
        raise RuntimeError('enable assertions')
    os.umask(0o077)
    for key in ('ZX_BENCH_STATIC_IMAGE', 'ZX_BENCH_BORROW_GUEST', 'ZIRAN_SHARE_IMAGE'):
        os.environ.pop(key, None)
    hashes = pilot.binaries('AB')
    guest = guest_range()
    probe = pilot.B/'build/workbook-grants'
    hashes['probe'] = pilot.digest(probe)
    guest_range(probe)
    with tempfile.TemporaryDirectory() as tmp, pilot.server() as (name, conn), ExitStack() as stack:
        first, other = [start_editor(stack, conn, tmp, name, hashes, k, 0) for k in 'AB']
        hashes['ziran-ui'] = first['exe']
        for app in (first, other):
            backing(app, hashes, guest)
        env = pilot.profile(Path(tmp)/'probe', name)
        path = pilot.fixture(env, 'B', 29)
        root = Path(env['WERK_DATA'])
        (root/'grant-test').touch(exist_ok=False)
        env['WORKBOOK_TEST_OUTSIDE'] = str(first['path'])
        original = pilot.digest(first['path'])
        before = path.stat().st_ino
        child = stack.enter_context(pilot.process([probe], env=env, cwd=pilot.B))
        deadline = time.monotonic()+30
        while not (root/'ready').exists():
            if child.poll() is not None or time.monotonic() > deadline:
                raise RuntimeError(f'grant probe failed before close, status {child.poll()}')
            time.sleep(.05)
        assert pilot.digest(first['path']) == original
        assert before != path.stat().st_ino
        pilot.check(env, path, 29)
        before = path.stat().st_ino
        finish_editor(conn, first)
        assert pilot.digest(first['path']) == original
        (root/'closed').touch(exist_ok=False)
        if child.wait(timeout=30):
            raise RuntimeError('grant probe failed after close')
        assert before != path.stat().st_ino
        pilot.check(env, path, 29)
        save(conn, other, 7890)
        finish_editor(conn, other)
        assert pilot.digest(first['path']) == original
        pilot.check(first['env'], first['path'], first['value'])
        assert hashes['probe'] == pilot.digest(probe)
        print(json.dumps(dict(hashes=hashes, denied_before_and_after=True, private_saves=2)))


if __name__ == '__main__':
    run()
