#!/usr/bin/env python3
"""Drive Jungle's shipping ZX01 package on a private Linux display."""
import argparse
from contextlib import contextmanager
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
from platform import machine, processor
import sqlite3
import subprocess as sp
from tempfile import TemporaryDirectory
from time import monotonic, sleep

from PIL import ImageGrab, ImageStat

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
APP = ROOT.parent / 'waozi/jungle'

# The four horizontal bands cover the illustrated part of each screen.
EXPECTED = json.loads((HERE / 'regions.json').read_text())
WALK = [('library', None), ('pictures', (220, 330)), ('landscapes', (825, 92)),
        ('mountain', (120, 205)), ('snow', (900, 300)), ('landscapes', (30, 30)),
        ('advanced', (950, 92)), ('library', (30, 30)), ('all', (1050, 330)),
        ('fairy', (590, 92)), ('tale', (420, 300)), ('page2', (950, 325)),
        ('fairy', (30, 30)), ('animals', (697, 91)), ('mowgli', (795, 90)),
        ('chaptergrid', (640, 230)), ('chapterphone', (412, 850))]


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


@contextmanager
def managed(command, **kwargs):
    process = sp.Popen(command, **kwargs)
    try:
        yield process
    finally:
        process.terminate()
        try:
            process.wait(timeout=4)
        except sp.TimeoutExpired:
            process.kill()
            process.wait()


def check_frame(display, size, name):
    w, h = size
    image = ImageGrab.grab(xdisplay=display, bbox=(0, h // 5, w, h // 2))
    values = [round(v) for i in range(4) for v in ImageStat.Stat(
        image.crop((i * w // 4, 0, (i + 1) * w // 4, image.height))).mean]
    return max(abs(a - b) for a, b in zip(values, EXPECTED[name])), values


def replay(package, config, env):
    with TemporaryDirectory() as profile:
        env = dict(env, XDG_DATA_HOME=profile, XDG_CONFIG_HOME=profile)
        started = monotonic()
        with managed([package / 'ziran-ui', '--config', config], cwd=APP, env=env) as proc:
            def xdo(*args):
                return sp.check_output(['xdotool', *map(str, args)], env=env,
                                       text=True, timeout=15).strip()
            # xdotool --sync rounds startup up to its own polling interval.
            while True:
                try:
                    window = xdo('search', '--onlyvisible', '--name', '^Jungle Academy$')
                    break
                except sp.CalledProcessError as error:
                    if error.returncode != 1 or proc.poll() is not None or monotonic() - started > 15:
                        raise
                    sleep(.01)
            xdo('windowmove', window, 0, 0)
            samples = []
            size = (1280, 720)
            for name, action in WALK:
                if action:
                    started = monotonic()
                    if name == 'chapterphone':
                        size = action
                        xdo('windowsize', window, *size)
                    else:
                        xdo('mousemove', '--window', window, *action, 'mousedown', 1, 'mouseup', 1)
                while True:
                    error, values = check_frame(env['DISPLAY'], size, name)
                    elapsed = monotonic() - started
                    if error <= 8:
                        break
                    if proc.poll() is not None or elapsed > 12:
                        raise RuntimeError(f'{name}: expected {EXPECTED[name]}, saw {values}')
                    sleep(.01)
                status = Path(f'/proc/{proc.pid}/status').read_text().splitlines()
                rss = int(next(s for s in status if s.startswith('VmHWM:')).split()[1])
                samples.append(dict(screen=name, ms=round(elapsed * 1000, 2), peakKiB=rss,
                                    maxChannelError=error))
            mapped = str(package / 'program.so') in Path(f'/proc/{proc.pid}/maps').read_text()
            if mapped != (config.stem == 'zx01-aot'):
                raise RuntimeError('Unexpected native code mapping')
            db = Path(profile) / 'ziran/jungle/data.db'
            with sqlite3.connect(f'file:{db}?mode=ro', uri=True) as conn:
                turns = dict(conn.execute("SELECT key,text FROM app_state WHERE key LIKE 'read.%'"))
            if turns != {'read.first-mountain': '1', 'read.sweet-porridge': '1'}:
                raise RuntimeError(f'unexpected progress {turns}')
            return samples


def measure(package, options, revisions, build):
    env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                'ZIRAN_ZX01_JIT', 'ZIRAN_RUN_CONFIG', 'ZIRAN_RUN_CONFIG_FD', 'ZIRAN_EMBED_PARENT'):
        env.pop(key, None)
    launch = json.loads((package / 'launch.json').read_text())
    image = package / launch['image']
    with image.open('rb') as source:
        if source.read(4) != b'ZX01' or launch.get('aot') != 'program.so':
            raise RuntimeError('Expected a Linux ZX01 package with compiled code')
    launch['root'] = str(APP)
    with managed(['Xvfb', '-displayfd', '1', '-screen', '0', '1440x1000x24', '-nolisten', 'tcp'],
                 env=env, stdout=sp.PIPE, text=True) as display:
        number = display.stdout.readline().strip()
        if not number.isdecimal():
            raise RuntimeError('Private display failed')
        env['DISPLAY'] = ':' + number
        runs = {}
        if not options.zx01_aot:
            runs['zx01'] = []
        if not options.zx01:
            runs['zx01-aot'] = []
        for i in range(options.runs):
            for mode in list(runs)[::(-1 if i % 2 else 1)]:
                config = package / (mode + '.json')
                settings = launch.copy()
                if mode == 'zx01':
                    settings.pop('aot')
                config.write_text(json.dumps(settings))
                runs[mode].append(replay(package, config, env))
                print(mode, i + 1, runs[mode][-1][0], flush=True)
    metrics = []
    for key, label, unit, sample in [
        ('startup', 'Launch to illustrated library', 'ms', lambda s: s[0]['ms']),
        ('walk', 'Total interaction latency', 'ms', lambda s: round(sum(f['ms'] for f in s[1:]), 2)),
        ('memory', 'Peak resident memory', 'KiB', lambda s: s[-1]['peakKiB'])]:
        metrics.append(dict(id=key, name=label, unit=unit, lowerIsBetter=True,
                            samples={m: [sample(s) for s in series] for m, series in runs.items()}))
    files = [image, package / 'program.so', package / 'ziran-ui', package / 'launch.json']
    files.extend(package / item['path'] for item in launch['libraries'])
    artifacts = {str(f.relative_to(package)): dict(bytes=f.stat().st_size, sha256=digest(f))
                 for f in files}
    cpu = next((line.split(':')[1].strip() for line in Path('/proc/cpuinfo').read_text().splitlines()
                if line.startswith('model name')), processor())
    report = dict(schema=1, application='jungle', measured=datetime.now(timezone.utc).isoformat(),
                  platform=dict(id='linux', os='Linux', arch=machine(), execution='native'),
                  host=cpu,
                  inputs=dict(revisions=revisions, lock=digest(APP / 'ziran.lock'),
                              harness=digest(Path(__file__)), regions=digest(HERE / 'regions.json')),
                  participants={m: dict(label=m, status='passed') for m in runs}, build=build, artifacts=artifacts, metrics=metrics,
                  scenarios=runs, validation=dict(screens=len(WALK), progress=True, referenceAvailable=False,
                                                comparisonComputed=False))
    options.json.write_text(json.dumps(report, indent=2) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runs', type=int, default=3)
    parser.add_argument('--json', type=Path, default=HERE / 'linux.json')
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--zx01', action='store_true')
    modes.add_argument('--zx01-aot', action='store_true')
    options = parser.parse_args()
    if options.runs < 1:
        parser.error('positive run count required')
    with TemporaryDirectory() as temp:
        package = Path(temp) / 'runtime'
        revisions = {}
        for repo in (ROOT, APP):
            def git(*args):
                return sp.check_output(['git', *args], cwd=repo)
            diff = git('diff', '--binary', 'HEAD', '--', '.', ':(exclude)tests/benchmarks')
            revisions[repo.name] = dict(commit=git('rev-parse', 'HEAD').decode().strip(),
                                         trackedDiffSha256=hashlib.sha256(diff).hexdigest() if diff else None)
        start = monotonic()
        sp.run([ROOT / 'ziran', 'package', 'app.tsx', '-o', package], cwd=APP, check=True)
        measure(package, options, revisions, {'packageSeconds': round(monotonic() - start, 3)})


if __name__ == '__main__':
    main()
