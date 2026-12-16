#!/usr/bin/env python3
"""Build the same pending-image fixture for web and verify it in headless Chromium."""
import argparse
import functools
import http.server
import os
from pathlib import Path
import subprocess
import tempfile
import threading

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--artifacts', type=Path, required=True)
args = parser.parse_args()
assert not args.artifacts.resolve().is_relative_to(ROOT), 'artifacts must be outside checkout'
args.artifacts.mkdir(parents=True, exist_ok=True)
environment = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0')
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    environment.pop(key, None)

def run(*command):
    subprocess.run(command, cwd=ROOT, env=environment, timeout=180, check=True)

with tempfile.TemporaryDirectory(prefix='markdown-pending-web-') as temporary:
    scratch = Path(temporary)
    image = scratch / 'pending.zx'
    run('./ziran', 'build', str(FIXTURE / 'view.tsx'), '--target', 'zx', '-o', str(image))
    run('./ziran', 'build', str(image), '--target', 'web', '-o', str(scratch / 'view'))
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(scratch))
    with http.server.ThreadingHTTPServer(('127.0.0.1', 0), handler) as server:
        worker = threading.Thread(target=server.serve_forever)
        worker.start()
        try:
            run('node', str(FIXTURE / 'browser.mjs'), str(args.artifacts), f'http://127.0.0.1:{server.server_port}/view.html')
        finally:
            server.shutdown()
            worker.join(timeout=10)
