#!/usr/bin/env python3
"""Verify authenticated SVG images through the real native and web decoders."""
import argparse
import functools
import hashlib
import http.server
import json
import os
from pathlib import Path
import select
import signal
import subprocess
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--artifacts', type=Path)
args = parser.parse_args()
if args.artifacts and args.artifacts.resolve().is_relative_to(ROOT):
    parser.error('--artifacts must be outside the checkout')
environment = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none')
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    environment.pop(key, None)


def command(*parts, env=environment):
    return subprocess.check_output(parts, cwd=ROOT, env=env, timeout=180)


def native_pixels(capture):
    width, height = map(int, command('identify', '-format', '%w %h', str(capture)).split())
    rgb = command('convert', str(capture), '-depth', '8', 'rgb:-')
    assert len(rgb) == width * height * 3, 'native RGB dimensions'
    rows = []
    green_count = 0
    for y in range(height):
        xs = []
        for x in range(width):
            index = (y * width + x) * 3
            r, g, b = rgb[index:index + 3]
            if r < 50 and 65 < g < 140 and b < 110:
                xs.append(x)
        green_count += len(xs)
        if len(xs) > 150:
            rows.append((y, min(xs), max(xs) + 1))
    assert green_count > 8000, ('actual SVG green diagram ink missing', green_count)
    # The white app.zx label cuts through the green fill on its middle rows.
    assert len(rows) >= 35, ('canonical SVG image box missing', rows)
    box = [min(row[1] for row in rows), rows[0][0],
           max(row[2] for row in rows), rows[-1][0] + 1]
    assert abs(box[2] - box[0] - 178) <= 2, ('SVG image box width', box)
    assert abs(box[3] - box[1] - 54) <= 2, ('SVG image box height', box)
    origin_x, origin_y = box[0] - 181, box[1] - 84

    def pixel(x, y):
        index = ((origin_y + y) * width + origin_x + x) * 3
        return list(rgb[index:index + 3])

    assert pixel(190, 100) == [18, 104, 79], 'canonical green image box pixels'
    assert pixel(10, 200) == [255, 255, 255], 'canonical left node pixels'
    assert pixel(520, 200) == [255, 255, 255], 'canonical right node pixels'
    return dict(green_pixels=green_count, image_box=box)


command('python3', str(FIXTURE / 'generate.py'), '--check')
with tempfile.TemporaryDirectory(prefix='graphics-image-svg-') as temporary:
    scratch = Path(temporary)
    artifacts = args.artifacts or scratch
    artifacts.mkdir(parents=True, exist_ok=True)
    image = scratch / 'svg.zx'
    command('./ziran', 'build', str(FIXTURE / 'view.tsx'), '--target', 'zx', '-o', str(image))
    command('./ziran', 'build', str(image), '--target', 'web', '-o', str(scratch / 'view'))
    evidence = dict(image_sha256=hashlib.sha256(image.read_bytes()).hexdigest(),
                    svg_sha256=hashlib.sha256((ROOT / 'docs/ziran-architecture.svg').read_bytes()).hexdigest())
    display_command = ['Xvfb', '-displayfd', '1', '-screen', '0', '800x600x24', '-nolisten', 'tcp']
    with subprocess.Popen(display_command, env=environment, stdout=subprocess.PIPE) as display:
        try:
            assert select.select([display.stdout], [], [], 10)[0], 'private display startup timed out'
            number = display.stdout.readline().decode().strip()
            assert number.isdigit(), 'private display allocation failed'
            private = dict(environment, DISPLAY=':' + number)
            with subprocess.Popen(['stdbuf', '-oL', './ziran', 'run', str(image)],
                                  cwd=ROOT, env=private, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, start_new_session=True) as app:
                output = bytearray()
                try:
                    deadline = time.monotonic() + 90
                    receipt = b'PASS SVG actual platform decoder ready'
                    while time.monotonic() < deadline:
                        if select.select([app.stdout], [], [], .1)[0]:
                            part = os.read(app.stdout.fileno(), 4096)
                            if not part:
                                break
                            output.extend(part)
                        if receipt in output or app.poll() is not None:
                            break
                    assert receipt in output, output.decode(errors='replace')[-12000:]
                    assert b'PASS SVG record authentication and rejection cases' in output
                    assert app.poll() is None, 'native image consumer exited'
                    window = command('xdotool', 'search', '--onlyvisible', '--name',
                                     '^Graphics SVG image regression$', env=private).decode().splitlines()[0]
                    capture = artifacts / 'svg-native.png'
                    # The decoder reports before the first frame shows its picture.
                    deadline = time.monotonic() + 20
                    while time.monotonic() < deadline:
                        time.sleep(.2)
                        command('import', '-window', window, str(capture), env=private)
                        if int(command('identify', '-format', '%k', str(capture))) > 100:
                            break
                    evidence['native'] = native_pixels(capture)
                    evidence['native']['status'] = 'passed'
                finally:
                    try:
                        os.killpg(app.pid, signal.SIGTERM)
                    except ProcessLookupError:
                        pass
                    app.wait(timeout=10)
                    (artifacts / 'native.log').write_bytes(output)
                    (artifacts / 'results.json').write_text(json.dumps(evidence, indent=2) + '\n')
        finally:
            display.terminate()
            display.wait(timeout=10)
    print('PASS SVG graphics handle actual native decoder and pixels')
    handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(scratch))
    with http.server.ThreadingHTTPServer(('127.0.0.1', 0), handler) as server:
        worker = threading.Thread(target=server.serve_forever)
        worker.start()
        try:
            web_output = command('node', str(FIXTURE / 'browser.mjs'), str(artifacts),
                                 f'http://127.0.0.1:{server.server_port}/view.html')
            print(web_output.decode().strip())
            evidence['web'] = json.loads((artifacts / 'web-results.json').read_text())
            evidence['status'] = 'passed'
            (artifacts / 'results.json').write_text(json.dumps(evidence, indent=2) + '\n')
        finally:
            server.shutdown()
            worker.join(timeout=10)
