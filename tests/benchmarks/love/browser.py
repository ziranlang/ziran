"""Run LÖVE.js and the Ziran web export in isolated Chromium profiles."""

from contextlib import contextmanager
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import platform
import shutil
import subprocess
from threading import Thread

from lib.platform import host_cpu, metadata
from upstream import artifact

HERE = Path(__file__).resolve().parent
PLAYER = 'c4f04e185033a7c9fbefa9be3bec88c41a90421b'
DIGESTS = {
    'love.js': '0e2b73b96a5cadd56e6c4f09300534f5acd0b6f4e7c0e1bb287e375e5c448c3b',
    'love.wasm': '16e74ba045aedb69311976854fea34956d53ef1a09ab33d18e6ddd7914be6af9',
    'love.worker.js': 'a9f7d20edc40feaa2b5a77a4f22697ffc9423f3824aa68ad769578e210bcd5f9',
}


class Handler(SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header('Cross-Origin-Opener-Policy', 'same-origin')
        self.send_header('Cross-Origin-Embedder-Policy', 'require-corp')
        super().end_headers()

    def log_message(self, *args):
        pass


def player(folder):
    local = os.getenv('LOVE_JS')
    for name, digest in DIGESTS.items():
        artifact(folder / name,
                 f'https://raw.githubusercontent.com/Davidobot/love.js/{PLAYER}/src/release/{name}',
                 digest, Path(local) / name if local else None)
    shutil.copyfile(HERE / 'love.html', folder / 'love.html')


@contextmanager
def prepare(folder, source, archive, args):
    chrome = shutil.which(os.getenv('CHROMIUM', 'chromium'))
    if not chrome:
        raise ValueError('Set CHROMIUM to a Chromium executable')
    version = subprocess.check_output([chrome, '--version'], text=True).strip()
    player(folder)
    subprocess.run(['./ziran', 'build', source, '--target', 'web', '-o', folder / 'zx'],
                   cwd=HERE.parents[2], timeout=1200, check=True)
    files = {p.name: p for p in folder.iterdir() if p.is_file()}
    files['browser.mjs'] = HERE / 'browser.mjs'
    with ThreadingHTTPServer(('127.0.0.1', 0), partial(Handler, directory=folder)) as server:
        thread = Thread(target=server.serve_forever)
        thread.start()

        def launch(runtime, pair):
            url = f'http://127.0.0.1:{server.server_port}/{runtime}.html'
            text = subprocess.check_output(['node', HERE / 'browser.mjs', chrome, url],
                                           timeout=700, text=True)
            return text, lambda path: path.rstrip('/').endswith('/ziran-love-benchmark')

        try:
            yield {'platform': metadata('web', device=version), 'cpu': host_cpu(),
                   'system': platform.platform(), 'filesystem': 'Browser virtual filesystem',
                   'love_js': PLAYER}, files, launch
        finally:
            server.shutdown()
            thread.join()
