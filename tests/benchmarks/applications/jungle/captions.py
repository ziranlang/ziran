#!/usr/bin/env python3
"""Verify Jungle's English Picture dictionary captions on the native AOT image.

A standalone companion to run.py: the timed walk, its five metrics and
linux.json stay untouched. Following Jungle's verification rule, the step
packages app.tsx with the checkout compiler and runs only the native AOT
participant on a private display with an isolated profile.

The step opens the book chooser's Picture dictionaries shelf and reads the
second row of English card titles with tesseract — the titles the renderer
corrupted as changing wrong glyphs. Every stage captures each card's title
repeatedly; each capture must read the expected English words and every
capture in a stage must read identically. The stage repeats after a genuine
reopen of a dictionary, so the check covers re-renders, not just the arrival
paint. The report lands in captions-linux.json.
"""
import argparse
from contextlib import contextmanager
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
from platform import machine, processor
import re
import shutil
import subprocess as sp
from tempfile import TemporaryDirectory
from time import monotonic, sleep

from PIL import ImageGrab, ImageStat

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
APP = ROOT.parents[1] / 'waozi/jungle'
SPEC = json.loads((HERE / 'captions-en.json').read_text())
# The chooser checkpoint reuses the walk's own region gate.
EXPECTED = json.loads((HERE / 'regions.json').read_text())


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


def words(text):
    return re.sub(r'[^a-z0-9]+', ' ', text.lower()).strip()


def verify(package, options, revisions, build):
    env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                'ZIRAN_ZX01_JIT', 'ZIRAN_RUN_CONFIG', 'ZIRAN_RUN_CONFIG_FD', 'ZIRAN_EMBED_PARENT'):
        env.pop(key, None)
    launch = json.loads((package / 'launch.json').read_text())
    image = package / launch['image']
    with image.open('rb') as source:
        if source.read(4) != b'ZX01' or launch.get('aot') != 'program.so':
            raise RuntimeError('Expected a Linux ZX01 package with compiled code')
    config = package / 'captions.json'
    config.write_text(json.dumps(dict(launch, root=str(APP))))
    width, height = SPEC['window']
    with managed(['Xvfb', '-displayfd', '1', '-screen', '0', '1440x1000x24',
                  '-nolisten', 'tcp'], env=env, stdout=sp.PIPE, text=True) as display:
        number = display.stdout.readline().strip()
        if not number.isdecimal():
            raise RuntimeError('Private display failed')
        env['DISPLAY'] = ':' + number
        # The isolated profile is set before the launch so the app never
        # touches the desktop user's saved Jungle data.
        with TemporaryDirectory() as profile:
            env = dict(env, XDG_DATA_HOME=profile, XDG_CONFIG_HOME=profile)
            with managed([package / 'ziran-ui', '--config', config], cwd=APP,
                         env=env) as proc:
                started = monotonic()

                def xdo(*args):
                    return sp.check_output(['xdotool', *map(str, args)], env=env,
                                           text=True, timeout=15).strip()

                def tap(point):
                    xdo('mousemove', '--window', window, *point, 'mousedown', 1,
                        'mouseup', 1)

                # xdotool --sync rounds startup up to its own polling interval.
                while True:
                    try:
                        window = xdo('search', '--onlyvisible', '--name',
                                     '^Jungle Academy$')
                        break
                    except sp.CalledProcessError as error:
                        if error.returncode != 1 or proc.poll() is not None \
                                or monotonic() - started > 15:
                            raise
                        sleep(.01)
                xdo('windowmove', window, 0, 0)
                xdo('windowsize', window, width, height)

                def settle_region(name):
                    deadline = monotonic() + 12
                    while True:
                        image = ImageGrab.grab(xdisplay=env['DISPLAY'],
                                               bbox=(0, height // 5, width, height // 2))
                        values = [round(v) for i in range(4) for v in ImageStat.Stat(
                            image.crop((i * width // 4, 0, (i + 1) * width // 4,
                                        image.height))).mean]
                        error = max(abs(a - b) for a, b in zip(values, EXPECTED[name]))
                        if error <= 8:
                            return
                        if proc.poll() is not None or monotonic() > deadline:
                            raise RuntimeError(f'{name}: expected {EXPECTED[name]}, '
                                               f'saw {values}')
                        sleep(.01)

                tool = shutil.which('tesseract')
                if not tool:
                    raise RuntimeError('tesseract with the eng language is required')

                def cell_text(index, band):
                    left = round(index * 251 + 12.5)
                    image = ImageGrab.grab(xdisplay=env['DISPLAY'],
                                           bbox=(left, band[0], left + 235, band[1]))
                    image = image.resize((image.width * 2, image.height * 2))
                    with TemporaryDirectory() as folder:
                        path = Path(folder) / 'cell.png'
                        image.save(path)
                        text = sp.check_output([tool, str(path), 'stdout', '-l', 'eng',
                                                '--psm', '6'], text=True, timeout=60)
                    return words(text)

                wanted = [words(title) for row in SPEC['rows']
                          for title in row['titles']]

                def read_row():
                    return [cell_text(index, row['band'])
                            for row in SPEC['rows']
                            for index in range(len(row['titles']))]

                def check_stage(name):
                    """Settle on the shelf, then read every card repeatedly."""
                    deadline = monotonic() + 12
                    while True:
                        reads = read_row()
                        if all(want in read for want, read in zip(wanted, reads)):
                            break
                        if proc.poll() is not None or monotonic() > deadline:
                            raise RuntimeError(f'{name}: dictionary shelf never '
                                               f'showed the English titles; '
                                               f'tesseract read {reads}')
                        sleep(.2)
                    captures = []
                    for _ in range(SPEC['rounds']):
                        captures.append(read_row())
                    for reads in captures:
                        for text, want in zip(reads, wanted):
                            missing = [word for word in want.split()
                                       if word not in text.split()]
                            if missing:
                                raise RuntimeError(f'{name}: card title reads as '
                                                   f'{text!r}, missing {missing}')
                        if reads != captures[0]:
                            raise RuntimeError(f'{name}: card titles changed '
                                               f'between reads: {captures}')
                    print(name, 'captions ok:', reads, flush=True)
                    return dict(stage=name, captures=SPEC['rounds'],
                                titles=len(wanted))

                settle_region('welcome')
                tap((175, 420))
                settle_region('library')
                tap(SPEC['shelfCard'])
                stages = [check_stage('arrival')]
                tap(SPEC['reopenCard'])
                deadline = monotonic() + 12
                while True:
                    image = ImageGrab.grab(xdisplay=env['DISPLAY'],
                                           bbox=(0, 0, width, height))
                    with TemporaryDirectory() as folder:
                        path = Path(folder) / 'frame.png'
                        image.save(path)
                        text = sp.check_output([tool, str(path), 'stdout', '-l', 'eng'],
                                               text=True, timeout=60)
                    if words(SPEC['readerMarker']) in words(text):
                        break
                    if proc.poll() is not None or monotonic() > deadline:
                        raise RuntimeError('dictionary reader never opened; '
                                           f'tesseract read {text!r}')
                    sleep(.2)
                tap(SPEC['backButton'])
                stages.append(check_stage('reopen'))
                report = dict(schema=1, application='jungle-captions',
                              measured=datetime.now(timezone.utc).isoformat(),
                              platform=dict(id='linux', os='Linux', arch=machine(),
                                            execution='native'),
                              host=next((line.split(':')[1].strip() for line in
                                         Path('/proc/cpuinfo').read_text().splitlines()
                                         if line.startswith('model name')), processor()),
                              inputs=dict(revisions=revisions,
                                          lock=digest(APP / 'ziran.lock'),
                                          harness=digest(Path(__file__)),
                                          captions=digest(HERE / 'captions-en.json')),
                              mode='zx01-aot', rounds=SPEC['rounds'],
                              build=build, stages=stages,
                              titleReads=sum(s['titles'] * s['captures'] for s in stages),
                              status='passed')
                options.json.write_text(json.dumps(report, indent=2) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--json', type=Path, default=HERE / 'captions-linux.json')
    options = parser.parse_args()
    with TemporaryDirectory() as temp:
        package = Path(temp) / 'runtime'
        revisions = {}
        for repo in (ROOT, APP):
            def git(*args):
                return sp.check_output(['git', *args], cwd=repo)
            diff = git('diff', '--binary', 'HEAD', '--', '.',
                       ':(exclude)tests/benchmarks')
            revisions[repo.name] = dict(commit=git('rev-parse', 'HEAD').decode().strip(),
                                        trackedDiffSha256=hashlib.sha256(diff).hexdigest()
                                        if diff else None)
        start = monotonic()
        sp.run([ROOT / 'ziran', 'package', 'app.tsx', '-o', package], cwd=APP, check=True)
        verify(package, options, revisions,
               {'packageSeconds': round(monotonic() - start, 3)})
        print('captions report:', options.json)


if __name__ == '__main__':
    main()
