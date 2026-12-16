#!/usr/bin/env python3
"""Verify pending Markdown images and signal-driven resolution on a private display."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import select
import signal
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--target', choices=('zx', 'native'), default='zx')
parser.add_argument('--artifacts', type=Path, required=True)
args = parser.parse_args()
assert not args.artifacts.resolve().is_relative_to(ROOT), 'artifacts must be outside checkout'
args.artifacts.mkdir(parents=True, exist_ok=True)
environment = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none')
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    environment.pop(key, None)

def command(*parts, env=environment):
    with subprocess.Popen(parts, cwd=ROOT, env=env, stdout=subprocess.PIPE, start_new_session=True) as process:
        try:
            output, _ = process.communicate(timeout=600)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)
            process.communicate()
            raise
        if process.returncode:
            raise subprocess.CalledProcessError(process.returncode, parts, output=output)
        return output

def collect(app, output, seconds=.3):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if select.select([app.stdout], [], [], .03)[0]:
            part = os.read(app.stdout.fileno(), 4096)
            if not part:
                break
            output.extend(part)

def geometry(capture):
    width, height = map(int, command('identify', '-format', '%w %h', str(capture)).split())
    rgb = command('convert', str(capture), '-depth', '8', 'rgb:-')
    red, green = [], []
    for y in range(60, height):
        for x in range(width):
            r, g, b = rgb[(y * width + x)*3:(y * width + x)*3+3]
            if r > 180 and g < 50 and b < 50:
                red.append((x, y))
            if abs(r - 23) < 3 and abs(g - 104) < 3 and abs(b - 80) < 3:
                green.append((x, y))
    def bands(points):
        result = []
        for y in sorted({p[1] for p in points}):
            if not result or y - result[-1][-1] > 4:
                result.append([y])
            else:
                result[-1].append(y)
        return [[b[0], b[-1]] for b in result]
    return dict(prose_bands=bands(red), image_bands=bands(green), image_pixels=len(green))

with tempfile.TemporaryDirectory(prefix='markdown-pending-image-') as temporary:
    image = Path(temporary) / ('pending.zx' if args.target == 'zx' else 'pending')
    command('./ziran', 'build', str(FIXTURE / 'view.tsx'), '--target', args.target, '-o', str(image))
    evidence = dict(target=args.target, image_sha256=hashlib.sha256(image.read_bytes()).hexdigest(), stages=[])
    with subprocess.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', '800x600x24', '-nolisten', 'tcp'], env=environment, stdout=subprocess.PIPE) as display:
        try:
            assert select.select([display.stdout], [], [], 10)[0], 'display timeout'
            number = display.stdout.readline().decode().strip()
            assert number.isdigit(), 'private display allocation failed'
            private = dict(environment, DISPLAY=':' + number)
            launch = ['./ziran', 'run', str(image)] if args.target == 'zx' else [str(image)]
            with subprocess.Popen(['stdbuf', '-oL'] + launch, cwd=ROOT, env=private, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, start_new_session=True) as app:
                output = bytearray()
                try:
                    window = None
                    deadline = time.monotonic() + 90
                    while time.monotonic() < deadline:
                        collect(app, output, .03)
                        assert app.poll() is None, output.decode(errors='replace')[-4000:]
                        found = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', '^Markdown pending image regression$'], env=private, capture_output=True, text=True)
                        if found.returncode == 0 and found.stdout.strip():
                            window = found.stdout.splitlines()[0]
                            break
                    assert window, 'window did not map: ' + output.decode(errors='replace')[-4000:]
                    def click(x, y):
                        command('xdotool', 'mousemove', '--window', window, str(x), str(y), env=private)
                        collect(app, output, .25)
                        command('xdotool', 'click', '1', env=private)
                        collect(app, output, .3)
                    def check(name, count):
                        collect(app, output, .4)
                        assert app.poll() is None, output.decode(errors='replace')[-4000:]
                        capture = args.artifacts / (name + '.png')
                        command('import', '-window', window, str(capture), env=private)
                        measured = geometry(capture)
                        evidence['stages'].append(dict(name=name, **measured))
                        assert len(measured['prose_bands']) == 3, ('surrounding prose missing', measured)
                        assert len(measured['image_bands']) == count, (name, count, measured)
                        assert measured['image_pixels'] > 1500 * count if count else measured['image_pixels'] == 0
                        assert b'ERROR' not in output, output.decode(errors='replace')[-4000:]
                    check('initial-pending', 0)
                    click(70, 30)
                    assert output.count(b'READY first') == 1
                    check('undefined-ready', 1)
                    click(250, 30)
                    assert output.count(b'READY second') == 1
                    check('both-ready', 2)
                    click(440, 30)
                    assert output.count(b'RESET pending') == 1
                    check('reset-pending', 0)
                    click(250, 30)
                    assert output.count(b'READY second') == 2
                    check('null-ready', 1)
                    click(70, 30)
                    assert output.count(b'READY first') == 2
                    check('both-ready-reversed', 2)
                    evidence['status'] = 'passed'
                finally:
                    try:
                        os.killpg(app.pid, signal.SIGTERM)
                    except ProcessLookupError:
                        pass
                    app.wait(timeout=10)
                    (args.artifacts / 'native.log').write_bytes(output)
                    (args.artifacts / 'results.json').write_text(json.dumps(evidence, indent=2) + '\n')
        finally:
            display.terminate()
            display.wait(timeout=10)
print('PASS pending undefined/null Markdown images, preserved prose, independent resolution and cache reuse')
