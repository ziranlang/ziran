"""Exercise actual X selections and the ZX clipboard client under a private Xvfb."""
import hashlib
import json
import os
from pathlib import Path
import select
import struct
import subprocess
import sys
import tempfile
import time
import zlib

from Xlib import X, Xatom, display, protocol


def large_png():
    # Uncompressed RGB scanlines exceed the URI limit and contain many NULs.
    def chunk(kind, data):
        return (struct.pack('>I', len(data)) + kind + data +
                struct.pack('>I', zlib.crc32(kind + data)))
    header = struct.pack('>IIBBBBB', 1024, 512, 8, 2, 0, 0, 0)
    rows = (b'\0' + bytes(range(256)) * 12) * 512
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) +
            chunk(b'IDAT', zlib.compress(rows, 0)) + chunk(b'IEND', b''))


def exercise(directory):
    db = display.Display()
    owner = db.screen().root.create_window(0, 0, 1, 1, 0, X.CopyFromParent)
    clipboard, targets, incr, image, text, files = map(db.intern_atom, (
        'CLIPBOARD', 'TARGETS', 'INCR', 'image/png', 'UTF8_STRING', 'text/uri-list'))
    owner.set_selection_owner(clipboard, X.CurrentTime)
    db.sync()

    def paste(offers):
        env = dict(os.environ, TMPDIR=str(directory), ZX_NAMESPACE_ROOT=str(directory))
        child = subprocess.Popen(['./ziran', 'run', 'tests/clipboard/x11.ts'],
                                 stdout=subprocess.PIPE, env=env)
        pending = None
        deadline = time.monotonic() + 120
        try:
            while child.poll() is None:
                assert time.monotonic() < deadline, 'clipboard probe timed out'
                if not db.pending_events() and not select.select([db], [], [], .05)[0]:
                    continue
                e = db.next_event()
                if e.type == X.SelectionRequest:
                    win, prop = e.requestor, e.property
                    if e.target == targets:
                        win.change_property(prop, Xatom.ATOM, 32, [targets, *offers])
                    elif e.target not in offers:
                        prop = X.NONE
                    elif len(offers[e.target]) > 65536:
                        pending = (win, prop, e.target, offers[e.target])
                        win.change_attributes(event_mask=X.PropertyChangeMask)
                        win.change_property(prop, incr, 32, [len(offers[e.target])])
                    else:
                        win.change_property(prop, e.target, 8, offers[e.target])
                    win.send_event(protocol.event.SelectionNotify(
                        time=e.time, requestor=win, selection=clipboard,
                        target=e.target, property=prop))
                elif pending and e.type == X.PropertyNotify and e.state == X.PropertyDelete:
                    win, prop, target, data = pending
                    assert e.atom == prop
                    win.change_property(prop, target, 8, data[:65536])
                    pending = (win, prop, target, data[65536:]) if data else None
                db.flush()
            assert child.returncode == 0, child.returncode
            return json.loads(child.stdout.read())
        finally:
            if child.poll() is None:
                child.kill()
            child.wait()

    for png in (Path('examples/module-libraries/fixtures/qr.png').read_bytes(), large_png()):
        result = paste({text: b'also text', image: png})
        assert result['ok'] and result['kind'] == 'image', result
        path = Path(result['path'])
        assert path.parent == directory and path.suffix == '.png'
        assert path.stat().st_mode & 0o777 == 0o600
        digest = hashlib.sha256(png).hexdigest()
        assert hashlib.sha256(path.read_bytes()).hexdigest() == digest
        print('X11 PNG', len(png), digest)
    assert paste({image: b'bad', text: b'also text'})['error'] == 'invalid'
    value = 'café\nsecond line\n'
    assert paste({text: value.encode()}) == dict(ok=True, kind='text', text=value)
    source = directory / 'two words'
    source.touch()
    assert paste({files: (source.as_uri() + '\r\n').encode()}) == dict(
        ok=True, kind='files', paths=['/two words'])
    assert paste({text: b''})['error'] == 'empty'
    db.close()
    print('X11 text, files, invalid and empty passed')


if __name__ == '__main__':
    if len(sys.argv) == 1:
        env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none')
        for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
            env.pop(name, None)
        subprocess.run([Path(__file__).resolve().parents[2] / 'tools/private-display', sys.executable, __file__, '--private'],
                       check=True, env=env)
    else:
        with tempfile.TemporaryDirectory() as root:
            exercise(Path(root).resolve())  # Pasted files must lie below the real root.
