"""React Native's Image loads addresses: http, files and data.

A server on this computer hands out the pictures. The page tells of each load event;
its picture shows that they are drawn. Nothing asks the server twice for a picture it
sent already, and leaving a page ends the request it waits for.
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
PAGE = ROOT / 'modules/react/tests/images.tsx'


def png(width, height, rgb):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    rows = (b'\0' + bytes(rgb) * width) * height
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))


RED = png(300, 200, (255, 0, 0))
asked = []
slow_ended = threading.Event()


class Pictures(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def answer(self, status, body=b'', **headers):
        self.send_response(status)
        self.send_header('Content-Length', str(len(body)))
        for name, value in headers.items():
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        asked.append(self.path)
        if self.path in ('/red.png', '/ahead.png', '/ahead.png?fading', '/there.png'):
            self.answer(200, RED)
        elif self.path == '/moved.png':
            self.answer(302, Location='/there.png')
        elif self.path == '/secret.png':
            self.answer(200 if self.headers.get('X-Key') == 'open' else 403, RED)
        elif self.path == '/words.png':
            self.answer(200, b'These are words and not a picture at all.')
        elif self.path.startswith('/slow.png'):
            self.send_response(200)
            self.send_header('Content-Length', '1000000')
            self.end_headers()
            try:
                for _ in range(300):
                    self.wfile.write(RED[:100])
                    self.wfile.flush()
                    time.sleep(0.05)
            except OSError:
                if self.path == '/slow.png':
                    slow_ended.set()
        else:
            self.answer(404)


def run(image, directory, name, pages):
    """Starts the page, goes on to the next one PAGES times and returns its lines."""
    log = Path(directory) / f'{name}.log'
    with log.open('w') as out:
        app = subprocess.Popen([ROOT / 'build/ziran-compile', 'run', image], cwd=ROOT, stdout=out,
                               stderr=subprocess.STDOUT)
    try:
        return pages(app, log)
    finally:
        app.kill()
        app.wait()


def wait_for(app, log, *words):
    for _ in range(1200):
        lines = log.read_text().splitlines()
        if all(word in lines for word in words):
            return lines
        assert app.poll() is None, lines
        time.sleep(0.1)
    raise AssertionError(f'waited for {words}: {log.read_text()}')


def onward():
    subprocess.run(['xdotool', 'mousemove', '100', '20', 'click', '1'], check=True)


def told(lines, name):
    return [line.removeprefix(name + ' ') for line in lines if line.startswith(name + ' ')]


def color(x, y):
    text = subprocess.run(['import', '-window', 'root', '-crop', f'1x1+{x}+{y}', '-depth', '8', 'txt:-'],
                          check=True, capture_output=True, text=True).stdout
    return text.split('#')[2][:6]


def wait_for_colors(wanted, x=30):
    for _ in range(50):
        found = [color(x, 60 + 40 * i) for i in range(len(wanted))]
        if found == wanted:
            return
        time.sleep(0.1)
    raise AssertionError(found)


def first_start(app, log):
    lines = wait_for(app, log, 'web end', 'moved end', 'secret end', 'data end',
                     'none error Unexpected HTTP code 404', 'text error Unknown image format')
    size = f'all {len(RED)}'
    loaded = ['load true 300 200', 'end']
    for name in ('web', 'moved', 'secret'):
        assert [line for line in told(lines, name) if line != size] == ['start', *loaded], lines
    assert told(lines, 'data') == ['start', 'load true 2 1', 'end'], lines
    assert told(lines, 'none')[0] == told(lines, 'text')[0] == 'start', lines
    wait_for_colors(['FF0000', 'FF0000', 'FF0000', '00FF00', '0000FF'])
    # A tint replaces the colors, by property or before it by style, and can be half transparent.
    wait_for_colors(['00FF00', '0000FF', '7F7FFF', 'FF0000'], 130)
    before = asked.count('/red.png')
    onward()
    lines = wait_for(app, log, 'again end')
    assert told(lines, 'again') == ['start', 'load true 300 200', 'end'], lines
    onward()
    wait_for(app, log, 'fading end', 'waiting start')
    # A changed picture, one that came after a slow one, none, a faded one and a default.
    wait_for_colors(['00FF00', 'FF0000', 'FFFFFF', 'FF0000', 'FFFF00'])
    assert slow_ended.wait(10), 'the request went on without its source'
    slow_ended.clear()
    onward()
    wait_for(app, log, 'slow start')
    for _ in range(100):
        if '/slow.png' in asked:
            break
        time.sleep(0.1)
    onward()
    lines = wait_for(app, log, 'kept memory 1')
    assert lines[lines.index('page asked') + 1:] == [
        'size 300 200', 'secret size 300 200', 'Unexpected HTTP code 404', 'ahead true',
        'kept memory 1'], lines
    assert told(lines, 'slow') == ['start'], lines
    assert slow_ended.wait(10), 'the request went on without its page'
    assert asked.count('/red.png') == before == 1, asked


def second_start(app, log):
    lines = wait_for(app, log, 'web end', 'secret end')
    assert 'load true 300 200' in told(lines, 'web'), lines


def inside(directory):
    server = ThreadingHTTPServer(('127.0.0.1', 0), Pictures)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    page = PAGE.read_text()
    address = f'http://127.0.0.1:{server.server_port}'
    assert 'http://127.0.0.1:1"' in page
    source = PAGE.with_name(f'images-{os.getpid()}.tsx')
    image = Path(directory) / 'images.zx'
    try:
        source.write_text(page.replace('http://127.0.0.1:1"', address + '"'))
        subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '-o', image], cwd=ROOT,
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    finally:
        source.unlink(missing_ok=True)
    os.environ['XDG_CACHE_HOME'] = os.environ['TEST_CACHE']
    run(image, directory, 'first', first_start)
    count = asked.count('/red.png')
    run(image, directory, 'second', second_start)
    assert asked.count('/red.png') == count, 'the second start did not use the cache on disk'
    print('PASS pictures by address load, tell of it, are kept and are given up')


def main():
    if '--inside' in sys.argv:
        with tempfile.TemporaryDirectory(prefix='react-images-') as folder:
            os.environ['TEST_CACHE'] = folder
            inside(folder)
    else:
        environment = {key: value for key, value in os.environ.items()
                       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY',
                                      'DBUS_SESSION_BUS_ADDRESS')}
        environment.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x400x24',
                        sys.executable, __file__, '--inside'], env=environment, check=True,
                       timeout=600)


if __name__ == '__main__':
    main()
