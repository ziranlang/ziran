#!/usr/bin/env python3
"""Click painted native popup icons and labels on a private Xvfb display."""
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
    return subprocess.check_output(parts, cwd=ROOT, env=env, timeout=180)

def collect(app, output, seconds=.3):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if select.select([app.stdout], [], [], .03)[0]:
            part = os.read(app.stdout.fileno(), 4096)
            if not part:
                break
            output.extend(part)

def targets(capture):
    width, height = map(int, command('identify', '-format', '%w %h', str(capture)).split())
    rgb = command('convert', str(capture), '-depth', '8', 'rgb:-')
    points = []
    for y in range(120, min(240, height)):
        for x in range(85, min(300, width)):
            r, g, b = rgb[(y * width + x)*3:(y * width + x)*3+3]
            if min(r, g, b) > 210:
                points.append((x, y))
    rows = []
    for y in sorted({p[1] for p in points}):
        if not rows or y - rows[-1][-1] > 4:
            rows.append([y])
        else:
            rows[-1].append(y)
    assert len(rows) == 3, ('expected three painted menu rows', rows)
    result = []
    for row in rows:
        icon = [p for p in points if p[1] in row and p[0] < 120]
        text = [p for p in points if p[1] in row and p[0] >= 120]
        assert icon and text, ('icon and label must paint', row)
        result.append(dict(icon=icon[len(icon)//2], text=text[len(text)//2]))
    return result

with tempfile.TemporaryDirectory(prefix='native-menu-actions-') as temporary:
    image = Path(temporary) / ('menu.zx' if args.target == 'zx' else 'menu')
    command('./ziran', 'build', str(FIXTURE / 'view.tsx'), '--target', args.target, '-o', str(image))
    evidence = dict(target=args.target, image_sha256=hashlib.sha256(image.read_bytes()).hexdigest(), clicks=[])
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
                        found = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', '^Native menu action regression$'], env=private, capture_output=True, text=True)
                        if found.returncode == 0 and found.stdout.strip():
                            window = found.stdout.splitlines()[0]
                            break
                    assert window, 'window did not map: ' + output.decode(errors='replace')[-4000:]
                    def click(x, y):
                        command('xdotool', 'mousemove', '--window', window, str(x), str(y), env=private)
                        collect(app, output, .25)
                        command('xdotool', 'click', '1', env=private)
                        collect(app, output, .3)
                    for hover in (False, True):
                        for row, action in enumerate(('new-task', 'orchestrator', 'archive')):
                            for part in ('icon', 'text'):
                                click(60, 60 if hover else 20)
                                capture = args.artifacts / f'menu-{hover}-{row}-{part}.png'
                                command('import', '-window', window, str(capture), env=private)
                                measured = targets(capture)
                                before = len(output)
                                click(*measured[row][part])
                                receipts = [s for s in output[before:].decode(errors='replace').splitlines() if s.startswith('ACTION ')]
                                expected = ['ACTION ' + action + ' dismissed']
                                evidence['clicks'].append(dict(hover=hover, row=row, part=part, point=measured[row][part], receipts=receipts))
                                assert receipts == expected, (evidence['clicks'][-1], expected)
                                if hover:
                                    assert b'HOVER rerender' in output[before:], 'pointer enter must rerender'
                    assert app.poll() is None, 'app exited during clicks'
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
print('PASS 12 actual native menu icon/text clicks, including hover rerender and dismiss-before-action')
