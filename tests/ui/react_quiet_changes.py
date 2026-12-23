"""A React Native page is built again only when a component changed. What changes without
one still appears: native props, animated values, the native driver, a scroll and the
focus asked for by a timer, a picture that comes late. A promise that changes a state too.
The page is tests/android/quiet_changes.tsx.
"""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib

ROOT = Path(__file__).resolve().parents[2]
PAGE = ROOT / 'tests/android/quiet_changes.tsx'
STEPS = ['native-props', 'value', 'driver', 'scroll', 'field', 'promise']
# The strips from the top on: which step makes each one red.
STRIPS = ['native-props', 'value', 'driver', 'scroll', 'promise']
picture_wanted = threading.Event()


def png():
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 4, 4, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress((b'\0' + b'\xff\0\0' * 4) * 4)) + chunk(b'IEND', b''))


class Pictures(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        picture_wanted.wait(60)
        body = png()
        self.send_response(200)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def red(strip):
    text = subprocess.run(['import', '-window', 'root', '-crop', f'1x1+30+{20 + 40 * strip}',
                           '-depth', '8', 'txt:-'], check=True, capture_output=True, text=True).stdout
    return text.split('#')[2][:6] == 'FF0000'


def inside(directory):
    log = Path(directory) / 'log'
    with log.open('w') as out:
        app = subprocess.Popen(['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
                                Path(directory) / 'page.zx'], cwd=ROOT, stdout=out, stderr=subprocess.STDOUT)

    def said(word, seconds=300):
        end = time.monotonic() + seconds
        while word not in log.read_text().splitlines():
            assert time.monotonic() < end and app.poll() is None, (word, app.poll(), log.read_text())
            time.sleep(0.02)

    try:
        for at, step in enumerate(STEPS):
            said(step)
            time.sleep(0.5)
            found = [red(strip) for strip in range(6)]
            wanted = [name in STEPS[:at + 1] for name in STRIPS] + [False]
            assert found == wanted, (step, found)
            if step == 'field':
                said('focused', 1)
        said('drawn 1')
        picture_wanted.set()
        end = time.monotonic() + 5
        while not red(5):
            assert time.monotonic() < end, ('the late picture did not appear', log.read_text())
            time.sleep(0.05)
    finally:
        app.kill()
        app.wait()
    print('PASS seven changes appeared, each by itself')


if len(sys.argv) > 1:
    server = ThreadingHTTPServer(('127.0.0.1', 0), Pictures)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    page = PAGE.with_name(f'quiet-{os.getpid()}.tsx')
    try:
        page.write_text(PAGE.read_text().replace('127.0.0.1:1/', f'127.0.0.1:{server.server_port}/'))
        subprocess.run([ROOT / 'build/ziran-compile', 'build', page, '-o',
                        Path(sys.argv[1]) / 'page.zx'], cwd=ROOT, check=True)
    finally:
        page.unlink(missing_ok=True)
    inside(sys.argv[1])
else:
    env = {key: value for key, value in os.environ.items() if key not in (
        'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    with tempfile.TemporaryDirectory(prefix='react-quiet-') as directory:
        subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 411x800x24',
                        sys.executable, __file__, directory], cwd=ROOT, env=env, check=True)
