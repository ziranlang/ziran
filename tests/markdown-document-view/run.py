#!/usr/bin/env python3
"""Verify README consumers; --render reuses one ZX image on native and web."""
import argparse
import functools
import http.server
import os
from pathlib import Path
import select
import shutil
import signal
import subprocess
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'tests/markdown-document-view'
parser = argparse.ArgumentParser()
parser.add_argument('--render', action='store_true',
                    help='native private Xvfb + headless browser')
parser.add_argument('--artifacts', type=Path,
                    help='optional screenshot directory outside the checkout')
args = parser.parse_args()
if args.artifacts and args.artifacts.resolve().is_relative_to(ROOT):
    parser.error('--artifacts must be outside the SDK checkout')
env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none')
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)

def run(*command):
    subprocess.run(command, cwd=ROOT, env=env, check=True, timeout=180)

run('./ziran', 'run', str(FIXTURE / 'cache-check.ts'))
run('./ziran', 'run', str(FIXTURE / 'check.ts'))
if args.render:
    with tempfile.TemporaryDirectory(prefix='markdown-document-') as scratch:
        scratch = Path(scratch)
        image = scratch / 'readme.zx'
        run('./ziran', 'build', str(FIXTURE / 'view.tsx'),
            '--target', 'zx', '-o', str(image))
        run('./ziran', 'build', str(image), '--target', 'web',
            '-o', str(scratch / 'view'))
        shutil.copytree(FIXTURE / 'images', scratch / 'images')
        # Both hosts consume the already-built portable image; no second UI.
        display_command = ['Xvfb', '-displayfd', '1', '-screen', '0',
                           '1024x800x24', '-nolisten', 'tcp']
        with subprocess.Popen(display_command,
                              env=env, stdout=subprocess.PIPE) as display:
            try:
                assert select.select([display.stdout], [], [], 10)[0], 'Xvfb startup timed out'
                number = display.stdout.readline().decode().strip()
                assert number.isdigit(), 'Xvfb did not allocate a private display'
                private = dict(env, DISPLAY=':' + number)
                app_command = ['stdbuf', '-oL', './ziran', 'run', str(image)]
                with subprocess.Popen(app_command, cwd=ROOT, env=private,
                                      stdout=subprocess.PIPE,
                                      stderr=subprocess.STDOUT,
                                      start_new_session=True) as app:
                    try:
                        tail = b''
                        deadline = time.monotonic() + 90
                        while time.monotonic() < deadline:
                            if select.select([app.stdout], [], [], .2)[0]:
                                chunk = os.read(app.stdout.fileno(), 4096)
                                if not chunk:
                                    break
                                tail = (tail + chunk)[-12000:]
                            if b'PASS Markdown document view README semantics' in tail:
                                break
                            if app.poll() is not None:
                                break
                        assert b'PASS Markdown document view README semantics' in tail, tail.decode(errors='replace')
                        time.sleep(.5)
                        assert app.poll() is None, 'native view exited after tree checks'
                        captures = args.artifacts or scratch
                        captures.mkdir(parents=True, exist_ok=True)
                        search = ['xdotool', 'search', '--onlyvisible', '--name',
                                  '^Markdown document regression$']
                        window = subprocess.check_output(
                            search, env=private, text=True, timeout=10
                        ).splitlines()[0]
                        for width in (393, 940):
                            subprocess.run(
                                ['xdotool', 'windowsize', '--sync', window,
                                 str(width), '760'],
                                env=private, check=True, timeout=10)
                            time.sleep(.2)
                            capture = captures / f'markdown-native-{width}.png'
                            subprocess.run(['import', '-window', window, str(capture)],
                                           env=private, check=True, timeout=10)
                            # This document starts with a heading. A blank first
                            # 200px caught mixed text being hoisted above it and
                            # consuming several hundred pixels in native layout.
                            contrast = subprocess.check_output(
                                ['convert', str(capture), '-crop', f'{width}x200+0+0',
                                 '-colorspace', 'Gray', '-format',
                                 '%[fx:standard_deviation]', 'info:'],
                                env=private, text=True, timeout=10)
                            assert float(contrast) > .01, 'native README starts with a blank viewport'
                        print('PASS Markdown README native private-display layout')
                    finally:
                        try:
                            os.killpg(app.pid, signal.SIGTERM)
                        except ProcessLookupError:
                            pass
                        app.wait(timeout=10)
            finally:
                display.terminate()
                display.wait(timeout=10)
        handler = functools.partial(http.server.SimpleHTTPRequestHandler,
                                    directory=str(scratch))
        with http.server.ThreadingHTTPServer(('127.0.0.1', 0), handler) as server:
            worker = threading.Thread(target=server.serve_forever)
            worker.start()
            try:
                run('node', str(FIXTURE / 'browser.mjs'), str(args.artifacts or scratch),
                    f'http://127.0.0.1:{server.server_port}/view.html')
            finally:
                server.shutdown()
                worker.join(timeout=10)
