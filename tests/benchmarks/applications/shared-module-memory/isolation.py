"""Publication and lifetime tests for the exact-image descriptor control."""
import contextlib
import errno
import fcntl
import os
import select
import subprocess
import tempfile
from pathlib import Path
from resident import ROOT, GUEST, sample

SEALS = fcntl.F_SEAL_GROW | fcntl.F_SEAL_SHRINK | fcntl.F_SEAL_WRITE | fcntl.F_SEAL_SEAL


def exercise(local, data, seal, expected, count=1):
    with contextlib.ExitStack() as stack:
        fd = os.memfd_create('zx-control', os.MFD_ALLOW_SEALING | os.MFD_CLOEXEC)
        peer = stack.enter_context(os.fdopen(fd, 'w+b', buffering=0))
        assert peer.write(data) == len(data)
        if seal:
            fcntl.fcntl(fd, fcntl.F_ADD_SEALS, SEALS)
            for action in (lambda: os.pwrite(fd, b'x', 0), lambda: os.ftruncate(fd, 1),
                           lambda: os.ftruncate(fd, len(data)+1)):
                try:
                    action()
                except OSError as err:
                    assert err.errno == errno.EPERM
                else:
                    raise AssertionError('write or resize succeeded')
        st = os.fstat(fd if expected == 'adopted' else local.fileno())
        children = []
        for _ in range(count):
            p = stack.enter_context(subprocess.Popen([ROOT/'build/memory-resident', str(local.fileno()),
                        'borrowed', '1', str(fd)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                        text=True, pass_fds=(fd, local.fileno())))
            children.append(p)
        peer.close()
        for p in children:
            assert p.stdout.readline().strip() == expected
        rows = [sample(p, st) for p in children]
        for p in children:
            p.stdin.write('\n')
            p.stdin.flush()
            assert p.wait(timeout=10) == 0
        print(count, expected, 'total PSS', sum(r['Pss'] for r in rows),
              'image PSS', sum(r['image']['Pss'] for r in rows))


def alias_and_invalid_original():
    with tempfile.TemporaryDirectory() as tmp, contextlib.ExitStack() as stack:
        alias = Path(tmp)/'guest.zx'
        alias.symlink_to(GUEST)
        st = GUEST.stat()
        children = []
        for path in (GUEST, alias):
            with path.open('rb') as stream:
                fd = stream.fileno()
                assert os.path.samestat(os.fstat(fd), st)
                child = stack.enter_context(subprocess.Popen(
                    [ROOT/'build/memory-resident', str(fd), 'borrowed', '1'],
                    pass_fds=(fd,), stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True))
                children.append(child)
                assert select.select([child.stdout], [], [], 10)[0]
        rows = [sample(child, st) for child in children]
        assert all(r['image']['Shared_Clean'] > 0 for r in rows)
        print('alias shared clean KiB', [r['image']['Shared_Clean'] for r in rows],
              'combined image PSS KiB', sum(r['image']['Pss'] for r in rows))

        # An offer cannot repair a truncated local header. Even a sealed,
        # byte-identical match must pass the ordinary reader before use.
        with GUEST.open('rb') as header:
            broken = header.read(4)
        alias.unlink()
        alias.write_bytes(broken)
        for payload, expected in ((GUEST.read_bytes(), 'private'), (broken, 'adopted')):
            with alias.open('rb') as original, os.fdopen(os.memfd_create(
                    'zx-control', os.MFD_ALLOW_SEALING | os.MFD_CLOEXEC), 'wb', buffering=0) as offer:
                assert offer.write(payload) == len(payload)
                fcntl.fcntl(offer, fcntl.F_ADD_SEALS, SEALS)
                fds = original.fileno(), offer.fileno()
                run = subprocess.run([ROOT/'build/memory-resident', str(fds[0]), 'borrowed',
                                      '1', str(fds[1])], pass_fds=fds, capture_output=True,
                                     text=True, timeout=10, stdin=subprocess.DEVNULL)
                assert run.returncode == 1 and run.stdout.strip() == expected and run.stderr
                print('invalid original refused', expected, run.stderr.strip())
        for child in reversed(children):
            child.stdin.write('\n')
            child.stdin.flush()
            assert child.wait(timeout=10) == 0


def replace_while_live():
    # Two separately built artifacts, no package writes. Swap a test-local name.
    with tempfile.TemporaryDirectory() as directory, contextlib.ExitStack() as stack:
        name = Path(directory)/'active.zx'
        other = Path(directory)/'next.zx'
        name.symlink_to(GUEST)
        other.symlink_to(ROOT.parents[1]/'kryon/workbook/build/workbook.zx')
        def start():
            with name.open('rb') as stream:
                fd = stream.fileno()
                child = stack.enter_context(subprocess.Popen([ROOT/'build/memory-resident',str(fd),'borrowed','1'],
                            pass_fds=(fd,), stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True))
                return child, sample(child, os.fstat(fd))['functions']
        old, n = start()
        os.replace(other, name)
        new, m = start()
        assert n != m
        other.symlink_to(GUEST)
        os.replace(other, name)
        restored, k = start()
        assert n == k
        for p in (new, old, restored):
            p.stdin.write('\n')
            p.stdin.flush()
            assert p.wait(timeout=10) == 0
        print('replacement and rollback', n, m, k)


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('enable assertions')
    alias_and_invalid_original()
    replace_while_live()
    with GUEST.open('rb') as local:
        data = local.read()
        for count in (2, 5, 10):
            exercise(local, data, True, 'adopted', count)
        exercise(local, data, False, 'private')
        exercise(local, data[:-1], True, 'private')
        exercise(local, data[:-1]+bytes([data[-1]^1]), True, 'private')
