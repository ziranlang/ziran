#!/usr/bin/env python3
"""Build the rendering fixtures, measure them on a private X server and report."""

import hashlib
import json
import os
import subprocess
import tempfile
import time
from collections import Counter
from contextlib import closing, contextmanager
from datetime import datetime, timezone
from pathlib import Path

from PIL import Image
from Xlib import X, display

import checks

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUTPUT = Path('/tmp/ziran-rendering.json')
WIDTHS = (360, 1080)


def digest(path):
    with path.open('rb') as source:
        return hashlib.file_digest(source, 'sha256').hexdigest()


def inputs():
    paths = [ROOT / name for name in ('Makefile', 'src/ui/graphical.mk', 'ziran',
                                      'tools/compiler-cache.py', 'tools/native-env')]
    paths.extend(HERE / name for name in ('run', 'measure.py', 'checks.py', 'layout.tsx',
                                          'layout.css', 'scene.tsx', 'canvas.ts'))
    for folder in ('src', 'modules/three', 'modules/graphics', 'modules/host', 'modules/avif'):
        paths.extend(p for p in (ROOT / folder).rglob('*')
                     if p.suffix in {'.c', '.h', '.inc', '.def', '.ts', '.tsx', '.json'}
                     and not {'build', 'web', 'android', 'windows'}.intersection(p.parts))
    return [{'path': str(p.relative_to(ROOT)), 'sha256': digest(p)} for p in sorted(paths)]


@contextmanager
def process(command, **options):
    with subprocess.Popen(command, **options) as child:
        try:
            yield child
        finally:
            if child.poll() is None:
                child.terminate()
                try:
                    child.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait()


def capture(window, width, height, top=0):
    raw = window.get_image(0, top, width, height, X.ZPixmap, 0xffffffff)
    if raw.depth != 24 or len(raw.data) != width * height * 4:
        raise RuntimeError('Expected 24-bit Xvfb with 32-bit pixel storage')
    return Image.frombytes('RGB', (width, height), raw.data, 'raw', 'BGRX')


def wait_for_paint(parent, child, width, height):
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        if child.poll() is not None:
            raise RuntimeError(f'Ziran exited with {child.returncode} before paint')
        for window in parent.query_tree().children:
            if window.get_attributes().map_state != X.IsViewable:
                continue
            geometry = window.get_geometry()
            if (geometry.width, geometry.height) != (width, height):
                continue
            image = capture(window, width, height)
            if image.getcolors(1) is None:
                return window
        time.sleep(0.025)
    raise RuntimeError('No painted window at the requested dimensions')


def frames(parent, child, width, height, motion):
    window = wait_for_paint(parent, child, width, height)

    # The initial ConfigureNotify can follow the first paint, especially on
    # the wide host. Read the final frame only after the resize has settled.
    start = time.monotonic()
    samples = []
    if motion:
        while time.monotonic() - start < 1.35:
            strip = capture(window, width, 20, 620)
            samples.append((time.monotonic() - start, strip))
            time.sleep(0.04)
    else:
        time.sleep(0.2)
    return capture(window, width, height), samples


def observe(connection, image, width, height):
    root = connection.screen().root
    parent = root.create_window(0, 0, width, height, 0, X.CopyFromParent)
    parent.map()
    connection.sync()
    try:
        with tempfile.TemporaryFile() as errors:
            with process(['./ziran', 'run', image], stderr=errors,
                         env=dict(os.environ, ZIRAN_EMBED_PARENT=str(parent.id))) as child:
                try:
                    return frames(parent, child, width, height, image.stem == 'layout')
                except RuntimeError as error:
                    errors.seek(0)
                    detail = errors.read(1200).decode(errors='replace').strip()
                    raise RuntimeError(f'{error}. {detail}') from error
    finally:
        parent.destroy()
        connection.sync()


def build(source, scratch):
    target = scratch / (Path(source).stem + '.zx')
    subprocess.run(['./ziran', 'build', HERE / source, '-o', target], check=True)
    return target


def measure(scratch):
    layout = build('layout.tsx', scratch)
    canvas = build('canvas.ts', scratch)
    scene = build('scene.tsx', scratch)
    results = []
    with closing(display.Display()) as connection:
        lines = subprocess.check_output(['./ziran', 'run', canvas], text=True,
                                        timeout=90).splitlines()
        if len(lines) != 3 * len(WIDTHS):
            raise RuntimeError('Incomplete Canvas readback')
        for i, width in enumerate(WIDTHS):
            cases = checks.Cases(width, results)
            frame, samples = observe(connection, layout, width, 680)
            cases.layout(frame)
            cases.animation(frame, samples)
            cases.canvas(lines[i * 3:i * 3 + 3])
            try:
                scene_frame, _ = observe(connection, scene, width, 240)
            except RuntimeError as error:
                cases.no_scene(str(error))
            else:
                cases.scene(scene_frame)
    return results


def main():
    if ('/xvfb-run.' not in os.environ.get('XAUTHORITY', '')
            or os.environ.get('HARMONY_DESKTOP_RECOVERY') != '0'):
        raise SystemExit('Use tests/coverage/rendering/run to start a private display')
    os.sched_setaffinity(0, {min(os.sched_getaffinity(0))})
    base = subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip()
    before = inputs()
    subprocess.run(['make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-ui',
                    'build/ziran-run'], check=True)
    with tempfile.TemporaryDirectory(prefix='ziran-rendering-') as scratch:
        results = measure(Path(scratch))
    for row in results:
        if row['status'] != 'pass':
            print(row['id'], row['status'], row['detail'])
    after = inputs()
    if before != after:
        changes = [x['path'] for x in before + after if x not in before or x not in after]
        raise RuntimeError(f'Source inputs changed while measuring: {sorted(set(changes))[:8]}')
    if len({row['id'] for row in results}) != len(results):
        raise RuntimeError('Duplicate rendering case ID')
    suite = dict(name='rendering', title='Visual rendering', scope=checks.SCOPE,
                 inputs=before, results=results)
    report = dict(measured=datetime.now(timezone.utc).isoformat(timespec='seconds'),
                  base=base, suites=[suite])
    with tempfile.NamedTemporaryFile(mode='w', dir=OUTPUT.parent, delete=False) as stream:
        json.dump(report, stream, indent=2)
        stream.write('\n')
    os.replace(stream.name, OUTPUT)
    print(OUTPUT, dict(Counter(row['status'] for row in results)))


if __name__ == '__main__':
    main()
