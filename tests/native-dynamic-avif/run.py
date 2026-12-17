#!/usr/bin/env python3
"""Build real native dynamic-asset consumers and measure their Xvfb pixels."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import select
import shutil
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--artifacts', required=True, type=Path)
parser.add_argument('--compiler', type=Path, default=ROOT / 'build/ziran-compile')
args = parser.parse_args()
assert not args.artifacts.resolve().is_relative_to(ROOT), 'Keep evidence outside Git'
args.artifacts.mkdir(parents=True, exist_ok=True)
environment = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT),
                   XMODIFIERS='@im=none')
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    environment.pop(key, None)


def command(*parts, env=environment, cwd=ROOT):
    return subprocess.check_output([str(p) for p in parts], cwd=cwd, env=env, timeout=240)


results = {}
with tempfile.TemporaryDirectory(prefix='dynamic-avif-') as temporary:
    scratch = Path(temporary)
    (scratch / 'assets').mkdir()
    provider = scratch / 'provider'
    provider.mkdir()
    for name in ('service.json', 'native.c', 'paths.h'):
        shutil.copyfile(ROOT / 'modules/assets' / name, provider / name)
    (scratch / 'ziran.toml').write_text(
        '[app]\nsource = "view.tsx"\n[services]\nassets = "provider"\n[dependencies]\n')
    command(args.compiler, 'update', cwd=scratch)
    # Generated test data, never a conversion of application assets.
    command('convert', '-size', '128x128', 'xc:none', '-fill', '#ff00ff',
            '-draw', 'rectangle 0,0 63,63', '-fill', '#00ff00',
            '-draw', 'rectangle 0,64 63,127', scratch / 'probe.png')
    command('avifenc', '--lossless', scratch / 'probe.png', scratch / 'assets/probe.avif')
    evidence_avif = args.artifacts / 'probe.avif'
    shutil.copyfile(scratch / 'assets/probe.avif', evidence_avif)
    results['fixture_sha256'] = hashlib.sha256(evidence_avif.read_bytes()).hexdigest()
    with subprocess.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', '640x480x24',
                           '-nolisten', 'tcp'], env=environment,
                          stdout=subprocess.PIPE) as display:
        try:
            assert select.select([display.stdout], [], [], 10)[0], 'Xvfb startup'
            number = display.stdout.readline().decode().strip()
            assert number.isdigit(), 'private display allocation'
            private = dict(environment, DISPLAY=':' + number)
            for frontend in ('tsx', 'c'):
                source = scratch / ('view.' + frontend)
                shutil.copyfile(FIXTURE / source.name, source)
                if frontend == 'tsx':
                    source.write_text(source.read_text().replace('ziran/assets/assets',
                                      str(ROOT / 'modules/assets/assets.ts')))
                if frontend == 'c':
                    shutil.copyfile(ROOT / 'modules/assets/client.c', scratch / 'client.c')
                    source.write_text('#include "client.c"\n' + source.read_text())
                image = scratch / (frontend + '.zx')
                binary = scratch / (frontend + '-native')
                command(args.compiler, 'build', source, '--target', 'zx', '-o', image)
                details = json.loads(command(args.compiler, 'inspect', image, '--details'))
                (args.artifacts / (frontend + '-details.json')).write_text(json.dumps(details, indent=2))
                assert not any(item['mime'].startswith('image/') for item in details['resources']), details['resources']
                graph = command(args.compiler, 'inspect', image, '--graph')
                (args.artifacts / (frontend + '-graph.txt')).write_bytes(graph)
                command(args.compiler, 'build', source, '--target', 'native', '-o', binary)
                log = args.artifacts / (frontend + '.log')
                with log.open('wb') as output, subprocess.Popen(
                        [str(binary)], env=private, stdout=output, stderr=subprocess.STDOUT) as app:
                    try:
                        deadline = time.monotonic() + 30
                        window = None
                        while time.monotonic() < deadline:
                            assert app.poll() is None, log.read_text()
                            search = subprocess.run(['xdotool', 'search', '--onlyvisible',
                                '--name', '^Dynamic AVIF regression$'], env=private,
                                capture_output=True, text=True, timeout=5)
                            if search.returncode == 0 and search.stdout.strip():
                                window = search.stdout.splitlines()[0]
                                break
                            time.sleep(.1)
                        assert window, 'native window did not map'
                        time.sleep(.5)
                        capture = args.artifacts / (frontend + '.png')
                        command('import', '-window', window, capture, env=private)
                        width, height = map(int, command('identify', '-format', '%w %h', capture).split())
                        rgb = command('convert', capture, '-depth', '8', 'rgb:-')
                        counts = dict(magenta=0, green=0, white=0)
                        for y in range(min(height, 128)):
                            for x in range(min(width, 128)):
                                r, g, b = rgb[(y * width + x) * 3:(y * width + x) * 3 + 3]
                                counts['magenta'] += r > 220 and g < 35 and b > 220
                                counts['green'] += r < 35 and g > 220 and b < 35
                                counts['white'] += min(r, g, b) > 235
                        results[frontend] = counts
                        (args.artifacts / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
                        assert counts['magenta'] > 2000, (frontend, counts, 'AVIF magenta pixels missing')
                        assert counts['green'] > 2000, (frontend, counts, 'AVIF green pixels missing')
                        assert counts['white'] > 6000, (frontend, counts, 'AVIF alpha must expose white background')
                    finally:
                        app.terminate()
                        app.wait(timeout=10)
        finally:
            display.terminate()
            display.wait(timeout=10)
print('PASS native TSX and C dynamic AVIF assets: magenta, green and alpha pixels')
