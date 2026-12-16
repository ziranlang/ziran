#!/usr/bin/env python3
"""Measure real native inline layout and dispatch in a private display."""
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
parser.add_argument('--artifacts', type=Path)
args = parser.parse_args()
if args.artifacts and args.artifacts.resolve().is_relative_to(ROOT):
    parser.error('Artifacts must be outside the checkout')
environment = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none')
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    environment.pop(key, None)


def command(*parts, env=environment):
    return subprocess.check_output(parts, cwd=ROOT, env=env, timeout=180)


def bounds(points, label):
    assert points, label + ' has no painted pixels'
    return (min(x for x, y in points), min(y for x, y in points),
            max(x for x, y in points) + 1, max(y for x, y in points) + 1)


def line_bands(points):
    rows = sorted({y for x, y in points})
    result = []
    for y in rows:
        if not result or y - result[-1][1] > 3:
            result.append([y, y])
        else:
            result[-1][1] = y
    return result


def geometry(path):
    width, height = map(int, command('identify', '-format', '%w %h', str(path)).split())
    rgb = command('convert', str(path), '-depth', '8', 'rgb:-')
    assert len(rgb) == width * height * 3, 'capture RGB dimensions'
    colors = {name: [] for name in ('red', 'green', 'magenta', 'white', 'blue', 'yellow')}
    for index in range(width * height):
        r, g, b = rgb[index * 3:index * 3 + 3]
        point = (index % width, index // width)
        if r > 180 and g < 65 and b < 65:
            colors['red'].append(point)
        if r < 30 and g > 240 and b < 30:
            colors['green'].append(point)
        if r > 240 and g < 30 and b > 240:
            colors['magenta'].append(point)
        if min(r, g, b) > 210 and max(r, g, b) - min(r, g, b) < 15:
            colors['white'].append(point)
        if r < 45 and 85 < g < 180 and b > 200:
            colors['blue'].append(point)
        if r > 180 and g > 180 and b < 65:
            colors['yellow'].append(point)

    block = bounds(colors['green'], 'inline block')
    assert (block[2] - block[0], block[3] - block[1]) == (40, 24), block
    image_rows = line_bands(colors['magenta'])
    assert len(image_rows) == 2, 'both packed inline images must paint'
    first_image = bounds([p for p in colors['magenta']
                          if image_rows[0][0] <= p[1] <= image_rows[0][1]], 'first image')
    assert (first_image[2] - first_image[0], first_image[3] - first_image[1]) == (24, 24), first_image
    checkbox = bounds([p for p in colors['white']
                       if block[1] - 20 <= p[1] < block[3] + 10], 'inline checkbox')
    assert 12 <= checkbox[2] - checkbox[0] <= 24, checkbox
    assert 12 <= checkbox[3] - checkbox[1] <= 24, checkbox
    blue_rows = line_bands(colors['blue'])
    assert len(blue_rows) >= 2, 'first and wrapped links must paint'
    first_blue = [p for p in colors['blue'] if blue_rows[0][0] <= p[1] <= blue_rows[0][1]]
    first_link = bounds(first_blue, 'first inline link')
    assert block[2] < checkbox[0] < checkbox[2] <= first_image[0] < first_image[2] < first_link[0], (
        block, checkbox, first_image, first_link)
    assert max(block[1], checkbox[1], first_image[1], first_link[1]) < min(
        block[3], checkbox[3], first_image[3], first_link[3]), 'inline objects must share a line'
    red = [p for p in colors['red'] if block[1] - 20 <= p[1] < block[3] + 10]
    assert any(x < block[0] for x, y in red), 'direct prefix text must precede inline block'
    assert any(block[2] < x < checkbox[0] for x, y in red), 'direct middle text must retain order'
    assert any(x > first_link[2] for x, y in red), 'direct suffix text must follow inline link'

    wrapped_rows = blue_rows[1:]
    for before, after in zip(wrapped_rows, wrapped_rows[1:]):
        assert abs(after[0] - before[0] - 32) <= 2, ('wrapped link line height', wrapped_rows)
    yellow_rows = line_bands(colors['yellow'])
    assert len(yellow_rows) >= 3, ('authored text must wrap', yellow_rows)
    for before, after in zip(yellow_rows, yellow_rows[1:]):
        assert abs(after[0] - before[0] - 40) <= 2, ('40px line height', yellow_rows)
    assert wrapped_rows[-1][1] < yellow_rows[0][0], 'paragraph order must be retained'
    last_blue = [p for p in colors['blue'] if wrapped_rows[-1][0] <= p[1] <= wrapped_rows[-1][1]]
    prefix = [p for p in red if p[0] < block[0]]
    return dict(block=block, checkbox=checkbox, image=first_image, first_link=first_link,
                wrapped_rows=wrapped_rows, text_rows=yellow_rows,
                first_click=first_blue[len(first_blue) // 2],
                wrapped_click=last_blue[len(last_blue) // 2],
                outside_click=prefix[len(prefix) // 2])


def collect_output(app, output, seconds, expected=None):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if select.select([app.stdout], [], [], .05)[0]:
            part = os.read(app.stdout.fileno(), 4096)
            if not part:
                break
            output.extend(part)
        if expected and expected in output:
            return
        if app.poll() is not None:
            break
    if expected:
        assert expected in output, output.decode(errors='replace')[-12000:]


with tempfile.TemporaryDirectory(prefix='native-inline-flow-') as temporary:
    scratch = Path(temporary)
    artifacts = args.artifacts or scratch
    artifacts.mkdir(parents=True, exist_ok=True)
    image = scratch / 'inline.zx'
    command('./ziran', 'build', str(FIXTURE / 'view.tsx'), '--target', 'zx', '-o', str(image))
    evidence = dict(image_sha256=hashlib.sha256(image.read_bytes()).hexdigest(), widths={})
    display_command = ['Xvfb', '-displayfd', '1', '-screen', '0', '1024x768x24', '-nolisten', 'tcp']
    with subprocess.Popen(display_command, env=environment, stdout=subprocess.PIPE) as display:
        try:
            assert select.select([display.stdout], [], [], 10)[0], 'private display startup timeout'
            number = display.stdout.readline().decode().strip()
            assert number.isdigit(), 'private display allocation failed'
            private = dict(environment, DISPLAY=':' + number)
            with subprocess.Popen(['stdbuf', '-oL', './ziran', 'run', str(image)],
                                  cwd=ROOT, env=private, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, start_new_session=True) as app:
                output = bytearray()
                try:
                    deadline = time.monotonic() + 90
                    window = None
                    while time.monotonic() < deadline:
                        collect_output(app, output, .01)
                        assert app.poll() is None, output.decode(errors='replace')[-12000:]
                        search = subprocess.run(
                            ['xdotool', 'search', '--onlyvisible', '--name', '^Native inline flow regression$'],
                            env=private, capture_output=True, text=True, timeout=5)
                        if search.returncode == 0 and search.stdout.strip():
                            window = search.stdout.splitlines()[0]
                            break
                        time.sleep(.1)
                    if not window:
                        tree = command('xwininfo', '-root', '-tree', env=private)
                        collect_output(app, output, .1)
                        process = Path(f'/proc/{app.pid}/cmdline').read_bytes().replace(b'\x00', b' ')
                        raise AssertionError('native fixture window did not map; process=' + str(app.poll()) + ' ' + process.decode() + '\n' + tree.decode() + '\n' + output.decode(errors='replace')[-12000:])
                    for width in (360, 640):
                        command('xdotool', 'windowsize', '--sync', window, str(width), '480', env=private)
                        time.sleep(.3)
                        capture = artifacts / f'inline-{width}.png'
                        command('import', '-window', window, str(capture), env=private)
                        measured = geometry(capture)
                        for name, receipt in (
                            ('first_click', b'PASS native first inline link click'),
                            ('wrapped_click', b'PASS native wrapped inline link click')
                        ):
                            prior = output.count(receipt)
                            x, y = measured[name]
                            command('xdotool', 'mousemove', '--window', window, str(x), str(y), 'click', '1', env=private)
                            collect_output(app, output, 5)
                            assert output.count(receipt) == prior + 1, output.decode(errors='replace')[-12000:]
                        prior = output.count(b'PASS native ')
                        x, y = measured['outside_click']
                        command('xdotool', 'mousemove', '--window', window, str(x), str(y), 'click', '1', env=private)
                        collect_output(app, output, .3)
                        assert output.count(b'PASS native ') == prior, 'plain text incorrectly activates link'
                        evidence['widths'][str(width)] = measured
                    assert len(evidence['widths']['360']['wrapped_rows']) > len(
                        evidence['widths']['640']['wrapped_rows']), 'narrow viewport must wrap more lines'
                    assert app.poll() is None, 'fixture exited during pointer checks'
                    evidence['status'] = 'passed'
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
print('PASS native direct text, inline objects, wrapping, line height and link dispatch at 360px/640px')
