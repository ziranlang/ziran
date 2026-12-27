#!/usr/bin/env python3
"""Drive Jungle's shipping Android package on the attached Moto.

Build the measured APK first, from the Jungle checkout, as an isolated test
identity that is uninstalled afterwards:

    cd ../../waozi/jungle
    ZIRAN_ANDROID_ABIS='armeabi-v7a' ZIRAN_ANDROID_PACKAGE=xyz.waozi.jungle.test \
      ZIRAN_ANDROID_APK=build/jungle-bench.apk android/build.sh build

Then run this harness on the desktop host with the phone connected, holding
the shared phone lock:

    flock -w 900 ~/.cache/harmony/moto.lock python3 -B android.py [--runs 3]

The Android package has one execution mode: the portable ZX image compiled to
native AOT code for the device ABI. There is no interpreter participant and no
Linux cross-check on this device, so the report keeps
`comparisonComputed: false`.

Startup is the `am start -S -W` TotalTime of six launches of the installed
app with warm caches; the first launch is dropped. Three measured sessions
then replay the matched bookshelf scenes: welcome -> book chooser -> Picture books shelf, Wild animals reader with narration paused and one page
turn forward and back, Stories -> Chapters filter -> Mowgli chapter grid, and
one swipe scroll of the grid. The response to every input is the first frame
the app commits after the input, read from
`dumpsys SurfaceFlinger --latency`; commit timestamps use the device's
CLOCK_MONOTONIC, which adb cannot read directly on Android 9 and which
diverges from /proc/uptime by the phone's accumulated suspend time, so each
session anchors the clock with its own launch: `am start -W` returns when the
first frame is drawn and the first commit row of the freshly created surface
is that frame. Use --review-dir to inspect each scene in the first session before publishing. Latencies include adb input
injection and measure frame production, not display presentation.
"""
import argparse, hashlib, json, re, subprocess as sp, time
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
APP = ROOT.parents[1] / 'waozi/jungle'
SERIAL = 'ZE2223BQZT'
PKG = 'xyz.waozi.jungle.test'
ACT = f'{PKG}/com.ziran.app.ZxActivity'
LAYER = f'SurfaceView - {ACT}#0'
SESSIONS = 3

# (event, kind, args, settle) on a moto e6 play (720 x 1560). tap-pause stills
# the narration before the page turns and the rest of the walk so idle
# narration frames never answer for the UI.
WALK = [
    ('tap-open-bookshelf', 'tap', (360, 520), 2.5),
    ('tap-picture-books', 'tap', (191, 590), 2.5),
    ('tap-wild-animals', 'tap', (180, 660), 2.5),
    ('tap-pause', 'tap', (261, 1411), 1.8),
    ('tap-page2', 'tap', (540, 900), 2.2),
    ('tap-page1', 'tap', (180, 900), 2.2),
    ('back-shelf', 'tap', (58, 108), 1.8),
    ('back-chooser', 'tap', (58, 108), 1.8),
    ('tap-stories', 'tap', (360, 986), 2.2),
    ('tap-chapters', 'tap', (360, 280), 1.8),
    ('tap-mowgli-grid', 'tap', (191, 700), 2.5),
    ('swipe-grid', 'swipe', (360, 1100, 360, 400), 2.5),
]
REVIEW_STEPS = {step[0] for step in WALK}


def adb(*args, timeout=300):
    return sp.run(['adb', '-s', SERIAL, *args], capture_output=True, text=True,
                  timeout=timeout, check=True).stdout


def commits():
    out = adb('shell', f"dumpsys SurfaceFlinger --latency '{LAYER}'")
    rows = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3:
            try:
                value = int(parts[1]) / 1e9
            except ValueError:
                continue
            if value > 0:
                rows.append(value)
    return rows


def screencap(name):
    got = sp.run(['adb', '-s', SERIAL, 'exec-out', 'screencap', '-p'],
                 capture_output=True, timeout=30, check=True)
    return got.stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apk', type=Path, default=APP / 'build/jungle-bench.apk')
    parser.add_argument('--runs', type=int, default=SESSIONS)
    parser.add_argument('--json', type=Path, default=HERE / 'android-welcome.json')
    parser.add_argument('--review-dir', type=Path, default=None,
                        help='save first-session screenshots for visual review')
    options = parser.parse_args()
    if options.runs < 1:
        parser.error('positive run count required')

    with options.apk.open('rb') as apk:
        digest = hashlib.file_digest(apk, 'sha256').hexdigest()
    installed = adb('shell', 'pm', 'path', PKG).strip().removeprefix('package:')
    if not installed or adb('shell', 'sha256sum', installed).split()[0] != digest:
        print('install:', adb('install', '-r', '-g', str(options.apk)).strip(), flush=True)
    previous = adb('shell', 'settings', 'get', 'global', 'stay_on_while_plugged_in').strip()
    try:
        measure(options, digest)
    finally:
        adb('shell', 'settings', 'put', 'global', 'stay_on_while_plugged_in', previous)
        adb('shell', 'am', 'force-stop', PKG)


def measure(options, digest):
    print('clear:', adb('shell', 'pm', 'clear', PKG).strip(), flush=True)
    adb('shell', 'input', 'keyevent', 'KEYCODE_WAKEUP')
    adb('shell', 'svc', 'power', 'stayon', 'true')

    startups = []
    for i in range(6):
        out = adb('shell', 'am', 'start', '-S', '-W', '-n', ACT)
        startups.append(dict(launch=i + 1,
                             thisMs=int(re.search(r'ThisTime: (\d+)', out).group(1)),
                             totalMs=int(re.search(r'TotalTime: (\d+)', out).group(1))))
        print('startup', startups[-1], flush=True)
        time.sleep(3)
    adb('shell', 'am', 'force-stop', PKG)
    time.sleep(1)

    sessions = {}
    for session in range(1, options.runs + 1):
        adb('shell', 'am', 'start', '-S', '-W', '-n', ACT)
        returned = time.monotonic()
        offset = None
        while time.monotonic() < returned + 8:
            rows = commits()
            if rows:
                offset = rows[0] - returned
                break
            time.sleep(0.05)
        if offset is None:
            raise RuntimeError('launch produced no committed frames')
        print(f'session {session} launch anchor offset {offset:.3f}', flush=True)
        time.sleep(4.5)
        steps = []
        for name, kind, args, settle in WALK:
            if PKG not in adb('shell', 'dumpsys window windows | grep mCurrentFocus'):
                raise RuntimeError(f'Jungle lost focus before {name}')
            started = time.monotonic()
            if kind == 'tap':
                adb('shell', 'input', 'tap', str(args[0]), str(args[1]))
            else:
                adb('shell', 'input', 'swipe', str(args[0]), str(args[1]),
                    str(args[2]), str(args[3]), '300')
            base = started + offset
            deadline = time.monotonic() + 6.0
            seen = []
            while time.monotonic() < deadline:
                rows = commits()
                seen = [r for r in rows if r > base]
                if seen and time.monotonic() + offset - seen[-1] > 0.5:
                    break
                time.sleep(0.06)
            if not seen:
                raise RuntimeError(f'No frame for {name}')
            commit = seen[0]
            latency = round((commit - base) * 1000, 1)
            steps.append(dict(event=name, inputHost=started, responseCommit=commit,
                              latencyMs=latency))
            print(session, name, latency, flush=True)
            time.sleep(settle)
            if session == 1:
                image = screencap(f's1-{name}.png')
                if options.review_dir is not None:
                    options.review_dir.mkdir(parents=True, exist_ok=True)
                    (options.review_dir / f's1-{name}.png').write_bytes(image)
        sessions[f'session{session}'] = dict(offset=offset, steps=steps)
        adb('shell', 'am', 'force-stop', PKG)
        time.sleep(1)

    revisions = {}
    for repo in (ROOT, APP, ROOT / 'src/compiler'):
        def git(*args):
            return sp.check_output(['git', *args], cwd=repo)
        diff = git('diff', '--binary', 'HEAD', '--', '.', ':(exclude)tests/benchmarks')
        revisions[repo.name] = dict(commit=git('rev-parse', 'HEAD').decode().strip(),
                                    trackedDiffSha256=hashlib.sha256(diff).hexdigest() if diff else None)
    report = dict(schema=1, application='jungle',
                  measured=datetime.now(timezone.utc).isoformat(),
                  platform=dict(id='android', os='Android', arch='armeabi-v7a',
                                execution='native AOT', device='moto e6 play', api=28),
                  host=adb('shell', 'getprop ro.product.board').strip() or 'mt6765',
                  inputs=dict(revisions=revisions,
                              lock=hashlib.sha256((APP / 'ziran.lock').read_bytes()).hexdigest(),
                              harness=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
                              apkSha256=digest),
                  participants={'zx01-aot': dict(label='zx01-aot (armeabi-v7a AOT)', status='passed')},
                  metrics=[
                      dict(id='startup', name='Process start to first drawn frame (am -W TotalTime)',
                           unit='ms', lowerIsBetter=True,
                           samples={'zx01-aot': [s['totalMs'] for s in startups[1:]]}),
                      dict(id='first-interaction', name='Open bookshelf to chooser',
                           unit='ms', lowerIsBetter=True,
                           samples={'zx01-aot': [s['steps'][0]['latencyMs']
                                                 for s in sessions.values()]}),
                      dict(id='scroll', name='Chapter-grid swipe to first scrolled frame',
                           unit='ms', lowerIsBetter=True,
                           samples={'zx01-aot': [s['steps'][-1]['latencyMs']
                                                 for s in sessions.values()]}),
                  ],
                  scenarios=sessions,
                  validation=dict(screens=len(WALK), sessionScreensSaved=options.review_dir is not None,
                                  progress=False, referenceAvailable=False,
                                  comparisonComputed=False,
                                  note='One execution mode on this device; no interpreter '
                                       'participant and no Linux cross-check. Latencies are '
                                       'frame-production times including adb input injection.'))
    options.json.write_text(json.dumps(report, indent=1) + '\n')
    print('wrote', options.json, flush=True)


if __name__ == '__main__':
    main()
