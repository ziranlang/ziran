"""Events of React Native's Image name their view, also during a layout animation."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import subprocess
import threading
import time

ROOT = Path(__file__).resolve().parents[2]


class Late(BaseHTTPRequestHandler):
    """Refuses a picture once the animation runs."""

    def log_message(self, *_):
        pass

    def do_GET(self):
        time.sleep(0.4)
        self.send_response(404)
        self.send_header('Content-Length', '0')
        self.end_headers()


server = ThreadingHTTPServer(('127.0.0.1', 0), Late)
threading.Thread(target=server.serve_forever, daemon=True).start()
env = {key: value for key, value in os.environ.items() if key not in (
    'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT),
           PICTURE=f'http://127.0.0.1:{server.server_port}/then.png')
result = subprocess.run(
    [ROOT / 'tools/private-display', ROOT / 'build/ziran-compile', 'run',
     'modules/react/tests/picture-targets.tsx'],
    cwd=ROOT, env=env, capture_output=True, text=True, timeout=240)
assert 'PASS events of pictures' in result.stdout, result.stdout + result.stderr
print('PASS events of pictures name their views')
