#!/usr/bin/env python3
"""Measure actual native image sizing and live handle replacement."""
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
parser.add_argument('--host', type=Path, help='Runner binary; requires --launch-config')
parser.add_argument('--launch-config', type=Path, help='Explicit provider config for --host')
parser.add_argument('--baseline', action='store_true')
parser.add_argument('--artifacts', type=Path, required=True)
args = parser.parse_args()
if bool(args.host) != bool(args.launch_config):
    parser.error('--host and --launch-config must be supplied together')
if args.baseline and not args.host:
    parser.error('--baseline requires an explicit old --host and --launch-config')
assert not args.artifacts.resolve().is_relative_to(ROOT), 'artifacts must be outside checkout'
args.artifacts.mkdir(parents=True, exist_ok=True)
environment = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none')
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    environment.pop(key, None)

def command(*parts, env=environment, timeout=30):
    with subprocess.Popen(parts, cwd=ROOT, env=env, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, start_new_session=True) as process:
        try:
            output, _ = process.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)
            process.communicate()
            raise
        if process.returncode:
            raise RuntimeError(str(parts) + '\n' + output.decode(errors='replace')[-4000:])
        return output

def stop(process):
    try:
        os.killpg(process.pid, signal.SIGTERM)
    except ProcessLookupError:
        pass
    try:
        process.wait(timeout=10)
    except subprocess.TimeoutExpired:
        os.killpg(process.pid, signal.SIGKILL)
        process.wait(timeout=10)

def consumer(directory):
    # Authenticate original binary sources without committing encoded duplicates.
    records = []
    sources = []
    for name, source, mime in (
        ('svg', ROOT / 'docs/ziran-architecture.svg', 'image/svg+xml'),
        ('png', ROOT / 'examples/counter/social.png', 'image/png'),
        ('webp', FIXTURE / 'social.webp', 'image/webp'),
    ):
        data = source.read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        record = dict(mime=mime, size=len(data), sha256=digest, hex=data.hex())
        records.append('export const ' + name + ' = ' + json.dumps(record) + ';')
        sources.append(dict(path=str(source.relative_to(ROOT)), size=len(data), sha256=digest))
    (directory / 'assets.ts').write_text('\n'.join(records) + '\n')
    template = (FIXTURE / 'view.tsx').read_text()
    for old, path in (
        ('../../modules/graphics/image', ROOT / 'modules/graphics/image'),
        ('../markdown-document-view/images/mark.png', ROOT / 'tests/markdown-document-view/images/mark.png'),
        ('./view.css', FIXTURE / 'view.css'),
    ):
        template = template.replace('"' + old + '"', json.dumps(os.path.relpath(path, directory)))
    source = directory / 'view.tsx'
    source.write_text(template)
    return source, sources

def launch_receipt(pid):
    process = Path('/proc') / str(pid)
    try:
        libraries = {line.split()[-1] for line in (process / 'maps').read_text().splitlines()
                     if line.split()[-1].endswith('.so')}
        for path in sorted(libraries):
            library = Path(path)
            if library.stat().st_size < 1000000 and b'zx_graphics_prepare\0' in library.read_bytes():
                # Reuse the actually loaded Graphics provider with its service.json
                # prepare ABI, rather than mistaking it for a C string transport.
                config = dict(root=str(ROOT), libraries=[dict(path=path, name='graphics',
                              entry='zx_graphics_prepare', stringService=False, ui=True)])
                return config, process / 'exe'
        children = (process / 'task' / str(pid) / 'children').read_text().split()
        for child in children:
            receipt = launch_receipt(int(child))
            if receipt:
                return receipt
    except (OSError, ValueError):
        return None
    return None

def collect(app, output, seconds=.3):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if select.select([app.stdout], [], [], .03)[0]:
            part = os.read(app.stdout.fileno(), 4096)
            if not part:
                break
            output.extend(part)

with tempfile.TemporaryDirectory(prefix='native-image-intrinsics-') as temporary:
    directory = Path(temporary)
    source, sources = consumer(directory)
    image = directory / 'images.zx'
    build = command('./ziran', 'build', str(source), '--target', 'zx', '-o', str(image), timeout=600)
    (args.artifacts / 'build.log').write_bytes(build)
    evidence = dict(target='zx', baseline=args.baseline, sources=sources,
                    image_sha256=hashlib.sha256(image.read_bytes()).hexdigest())
    if args.host:
        evidence['host'] = str(args.host.resolve())
        evidence['host_sha256'] = hashlib.sha256(args.host.read_bytes()).hexdigest()
        evidence['launch_config'] = json.loads(args.launch_config.read_text())
    with (args.artifacts / 'display.log').open('wb') as display_log, subprocess.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', '800x1600x24', '-nolisten', 'tcp'], env=environment, stdout=subprocess.PIPE, stderr=display_log, start_new_session=True) as display:
        try:
            assert select.select([display.stdout], [], [], 10)[0], 'display timeout'
            number = display.stdout.readline().decode().strip()
            assert number.isdigit(), 'private display allocation failed'
            private = dict(environment, DISPLAY=':' + number)
            launch = [str(args.host.resolve()), '--config', str(args.launch_config.resolve()), str(image)] if args.host else ['./ziran', 'run', str(image)]
            with subprocess.Popen(['stdbuf', '-oL'] + launch, cwd=ROOT, env=private, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, start_new_session=True) as app:
                output = bytearray()
                try:
                    window = None
                    deadline = time.monotonic() + 90
                    while time.monotonic() < deadline:
                        collect(app, output, .03)
                        assert app.poll() is None, output.decode(errors='replace')[-4000:]
                        found = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', '^Native image intrinsics$'], env=private, capture_output=True, text=True, timeout=5)
                        if found.returncode == 0 and found.stdout.strip():
                            window = found.stdout.splitlines()[0]
                            break
                    assert window, 'window did not map: ' + output.decode(errors='replace')[-4000:]
                    if not args.host:
                        receipt = launch_receipt(app.pid)
                        assert receipt, 'current runner launch receipt unavailable'
                        config, executable = receipt
                        evidence['launch_config'] = config
                        evidence['host_sha256'] = hashlib.sha256(executable.read_bytes()).hexdigest()
                        (args.artifacts / 'launch.json').write_text(json.dumps(config, indent=2) + '\n')
                    deadline = time.monotonic() + 15
                    while b'STAGE 2' not in output and time.monotonic() < deadline:
                        collect(app, output, .1)
                    assert b'STAGE 2' in output, output.decode(errors='replace')[-4000:]
                    boxes = {}
                    for line in output.decode(errors='replace').splitlines():
                        if line.startswith('BOX '):
                            _, stage, name, width, height = line.split()
                            boxes.setdefault(stage, {})[name] = [int(width), int(height)]
                    evidence['boxes'] = boxes
                    expected = dict(svg=[540, 280], png=[600, 315], webp=[180, 95],
                                    natural=[48, 48], height=[120, 63], fixed=[200, 50],
                                    aspect=[200, 100], max=[300, 158], flex=[48, 48],
                                    **{'live-auto': [270, 140], 'live-fixed': [270, 50]})
                    if args.baseline:
                        assert boxes['0']['svg'][1] == 60, boxes
                        assert boxes['0']['png'][1] == 60, boxes
                        assert boxes['0']['webp'] == [54, 60], boxes
                    else:
                        for stage in ('0', '1', '2'):
                            expected['live-auto'] = [270, 142 if stage == '1' else 140]
                            assert boxes[stage] == expected, (stage, boxes[stage], expected)
                    command('import', '-window', window, str(args.artifacts / 'images.png'), env=private)
                    assert app.poll() is None, 'app exited during sizing'
                    evidence['status'] = 'passed'
                finally:
                    stop(app)
                    (args.artifacts / 'native.log').write_bytes(output)
                    (args.artifacts / 'results.json').write_text(json.dumps(evidence, indent=2) + '\n')
        finally:
            stop(display)
print('PASS native image intrinsic geometry' + (' old-height baseline' if args.baseline else ', authored constraints and live source changes'))
