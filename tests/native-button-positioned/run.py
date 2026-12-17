#!/usr/bin/env python3
"""Verify positioned image and badge children in real native buttons."""
import argparse
import json
import os
from pathlib import Path
import select
import signal
import subprocess
import tempfile
import time
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--artifacts', required=True, type=Path)
args = parser.parse_args()
assert not args.artifacts.resolve().is_relative_to(ROOT), 'Keep artifacts outside Git'
args.artifacts.mkdir(parents=True, exist_ok=True)
environment = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT), XMODIFIERS='@im=none')
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    environment.pop(key, None)

def command(*parts, env=environment, timeout=240):
    with subprocess.Popen([str(p) for p in parts], cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, start_new_session=True) as process:
        try:
            output, _ = process.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            stop(process)
            raise
        if process.returncode:
            raise RuntimeError(output.decode(errors='replace')[-4000:])
        return output

def stop(process):
    if process.poll() is None:
        os.killpg(process.pid, signal.SIGTERM)
    try:
        process.wait(timeout=10)
    except subprocess.TimeoutExpired:
        os.killpg(process.pid, signal.SIGKILL)
        process.wait(timeout=10)

with tempfile.TemporaryDirectory(prefix='native-button-positioned-') as temporary:
    scratch = Path(temporary)
    source = scratch / 'view.tsx'
    source.write_text((FIXTURE / 'view.tsx').read_text())
    (scratch / 'view.css').write_text((FIXTURE / 'view.css').read_text())
    command('convert', '-size', '64x64', 'xc:#ff00ff', scratch / 'marker.png')
    binary = scratch / 'buttons'
    (args.artifacts / 'build.log').write_bytes(command(ROOT / 'ziran', 'build', source, '--target', 'native', '-o', binary, timeout=600))
    with (args.artifacts / 'display.log').open('wb') as display_log, subprocess.Popen(
            ['Xvfb', '-displayfd', '1', '-screen', '0', '640x480x24', '-nolisten', 'tcp'],
            env=environment, stdout=subprocess.PIPE, stderr=display_log, start_new_session=True) as display:
        try:
            assert select.select([display.stdout], [], [], 10)[0], 'Xvfb startup timeout'
            number = display.stdout.readline().decode().strip()
            assert number.isdigit(), 'private display allocation failed'
            private = dict(environment, DISPLAY=':' + number)
            log = args.artifacts / 'app.log'
            with log.open('wb') as output, subprocess.Popen(['stdbuf', '-oL', str(binary)], env=private, stdout=output, stderr=subprocess.STDOUT, start_new_session=True) as app:
                try:
                    window = None
                    deadline = time.monotonic() + 30
                    while time.monotonic() < deadline:
                        assert app.poll() is None, log.read_text()
                        found = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', '^Positioned button children regression$'], env=private, capture_output=True, text=True, timeout=5)
                        if found.returncode == 0 and found.stdout.strip():
                            window = found.stdout.splitlines()[0]
                            break
                        time.sleep(.1)
                    assert window, 'native window did not map'
                    time.sleep(.4)
                    capture = args.artifacts / 'buttons.png'
                    command('import', '-window', window, capture, env=private, timeout=10)
                    image = Image.open(capture).convert('RGB')
                    results = {}
                    for name, left, top, width, flow_width in (('row', 40, 30, 160, 20), ('column', 240, 30, 160, 20), ('auto', 40, 170, 96, 96)):
                        colors = {}
                        for color, box, rgb in (
                            ('image', (left+12, top+14, left+76, top+78), (255,0,255)),
                            ('badge', (left+width-28, top+91, left+width-8, top+111), (0,255,0)),
                            ('flow', (left, top, left+flow_width, top+10), (0,0,255))):
                            crop = image.crop(box)
                            colors[color] = dict(actual=sum(pixel == rgb for pixel in crop.getdata()), expected=crop.width*crop.height)
                        results[name] = colors
                    (args.artifacts / 'results.json').write_text(json.dumps(results, indent=2)+'\n')
                    for name, colors in results.items():
                        for label, count in colors.items():
                            assert count['actual'] == count['expected'], (name, label, count)
                    for left, y in ((40,65),(240,65),(40,205)):
                        command('xdotool', 'mousemove', '--window', window, left+40, y, 'click', '1', env=private, timeout=10)
                    time.sleep(.3)
                    text = log.read_text()
                    assert 'PASS row button click' in text and 'PASS column button click' in text and 'PASS auto button click' in text, text
                finally:
                    stop(app)
        finally:
            stop(display)
print('PASS native row/column buttons: positioned images, bottom/right badges, in-flow children and clicks')
