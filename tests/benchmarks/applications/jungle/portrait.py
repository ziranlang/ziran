#!/usr/bin/env python3
"""Untimed Mowgli resize regression. Pass an existing Jungle Linux AOT package."""
import argparse
import json
import os
from pathlib import Path
import subprocess as sp
from tempfile import TemporaryDirectory
from time import monotonic, sleep

from PIL import Image, ImageChops, ImageGrab, ImageStat

from run import APP, WALK, check_frame, managed


def capture(package):
    env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                'ZIRAN_ZX01_JIT', 'ZIRAN_RUN_CONFIG', 'ZIRAN_RUN_CONFIG_FD', 'ZIRAN_EMBED_PARENT'):
        env.pop(key, None)
    launch = json.loads((package / 'launch.json').read_text())
    if launch.get('aot') != 'program.so':
        raise RuntimeError('Expected Jungle Linux AOT package')
    launch['root'] = str(APP)
    for key in ('image', 'aot'):
        launch[key] = str(package / launch[key])
    for lib in launch['libraries']:
        lib['path'] = str(package / lib['path'])
    with TemporaryDirectory() as profile, managed(
            ['Xvfb', '-displayfd', '1', '-screen', '0', '1440x1000x24', '-nolisten', 'tcp'],
            env=env, stdout=sp.PIPE, text=True) as server:
        number = server.stdout.readline().strip()
        if not number.isdecimal():
            raise RuntimeError('Private display failed')
        env.update(DISPLAY=':' + number, XDG_DATA_HOME=profile, XDG_CONFIG_HOME=profile)
        config = Path(profile) / 'portrait.json'
        config.write_text(json.dumps(launch))
        with managed([package / 'ziran-ui', '--config', config], cwd=APP, env=env) as proc:
            def xdo(*args):
                return sp.check_output(['xdotool', *map(str, args)], env=env,
                                       text=True, timeout=15).strip()

            window = xdo('search', '--sync', '--onlyvisible', '--name', '^Jungle Academy$')
            size = (1280, 720)
            xdo('windowmove', window, 0, 0, 'windowsize', window, *size)
            frames = {}
            for name, action, kind in WALK:
                if kind == 'tap':
                    xdo('mousemove', '--window', window, *action, 'mousedown', 1, 'mouseup', 1)
                elif kind == 'resize':
                    size = action
                    xdo('windowsize', '--sync', window, *size)
                elif kind == 'scroll':
                    xdo('mousemove', '--window', window, size[0] // 2, size[1] // 2)
                    for _ in range(action[1]):
                        xdo('click', '--window', window, 5)
                # Color gates are only for navigating to the chapter grid. The
                # portrait references themselves were captured with missing rows.
                if kind in ('settle', 'tap'):
                    deadline = monotonic() + 12
                    while check_frame(env['DISPLAY'], size, name)[0] > 8:
                        if proc.poll() is not None or monotonic() > deadline:
                            raise RuntimeError(f'Could not reach {name}')
                        sleep(.02)
                if name.startswith('chaptergrid') or name.startswith('chapterphone'):
                    sleep(1 if name == 'chapterphone-scrolled' else .15)
                    frames[name] = ImageGrab.grab(xdisplay=env['DISPLAY'], bbox=(0, 0, *size))
            # Exercise the controls only after the one-second checkpoint.
            for name, x in [('mute', 91), ('unmute', 91), ('languages', 203),
                            ('dismiss', None), ('stories', 35)]:
                if x is None:
                    xdo('key', '--window', window, 'Escape')
                else:
                    xdo('mousemove', '--window', window, x, 32, 'mousedown', 1, 'mouseup', 1)
                sleep(.2)
                frames[name] = ImageGrab.grab(xdisplay=env['DISPLAY'], bbox=(0, 0, *size))
            return frames


def difference(a, b):
    return max(ImageStat.Stat(ImageChops.difference(a, b)).mean)


def artwork_rows(frame):
    # Illustrations have hundreds of distinct colors per scanline. Captions,
    # rounded corners and gutters use only a few shades per card.
    start = None
    for y in range(64, frame.height + 1):
        art = y < frame.height and frame.crop((0, y, 206, y + 1)).getcolors(120) is None
        if art and start is None:
            start = y
        if not art and start is not None:
            if y - start >= 32:  # Ignore thin slivers at the scroll edges.
                yield start, y
            start = None


def identify(frame, covers, top, bottom):
    # Measure the card rather than assuming reflow succeeded. This also
    # identifies the stale 195px desktop cards in the broken portrait view.
    y = (top + bottom) // 2
    left = next(x for x in range(206) if frame.getpixel((x, y)) != frame.getpixel((0, 0)))
    width = 206 - 7 - left  # Half the 14px gutter on each side of center.
    height = round(width * 2 / 3)
    offset = height - (bottom - top) if top == 64 else 0
    pair = []
    for x in (left, 213):
        tile = frame.crop((x, top, x + width, bottom)).resize((24, 16))
        # Compare the visible portion of each actual chapter cover, including
        # partially scrolled rows. Reject ambiguous matches and unrelated art.
        scores = []
        for number, cover in enumerate(covers, 1):
            scale = cover.height / height
            sample = cover.crop((0, round(offset * scale), cover.width,
                                 round((offset + bottom - top) * scale)))
            scores.append((difference(tile, sample.resize(tile.size)), number))
        (error, chapter), (second, _) = sorted(scores)[:2]
        if error > 12 or second - error < 3:
            raise RuntimeError(f'Unrecognized cover at {x},{top}: {sorted(scores)[:2]}')
        pair.append(chapter)
    return pair


def verify(frames):
    covers = []
    for i in range(1, 37):
        with Image.open(APP / f'assets/jungle-book/two-homes/cover-{i:02}.shelf.avif') as image:
            covers.append(image.convert('RGB'))
    failures = []
    if difference(frames['chaptergrid'], frames['chaptergrid-scrolled']) < 10:
        failures.append('Desktop wheel did not advance the grid')
    positions = []
    for name in ('chapterphone', 'chapterphone-scrolled'):
        frame = frames[name]
        rows = list(artwork_rows(frame))
        chapters = [n for bounds in rows for n in identify(frame, covers, *bounds)]
        print(f'{name}: chapters {chapters}, artwork at {rows}')
        # Four wheel ticks leave the first pair above the portrait viewport.
        # The next two ticks clip chapter 3 but keep it identifiable.
        if chapters != list(range(3, 11)):
            failures.append(f'{name} expected consecutive chapter pairs 3–10')
        if rows:
            positions.append(rows[0][1])
        if frame.crop((0, 750, 412, 840)).getcolors(1):
            failures.append(f'{name} blank below desktop viewport')
        # Both widths use the same noncompact toolbar. Compare the actual
        # glyphs, excluding the button edges, against the pre-resize frame.
        for control, x in [('back', 35), ('audio', 91), ('flag', 203)]:
            box = (x - 14, 18, x + 14, 46)
            icon = frames['chaptergrid'].crop(box)
            if max(ImageStat.Stat(icon).stddev) < 25 or difference(icon, frame.crop(box)) > 5:
                failures.append(f'{name} missing {control}')
    if len(positions) == 2 and positions[1] >= positions[0]:
        failures.append('Portrait wheel did not advance the grid')

    grid = frames['chapterphone-scrolled']
    speaker = (77, 18, 105, 46)
    if (difference(grid.crop(speaker), frames['mute'].crop(speaker)) < 1 or
            difference(grid.crop(speaker), frames['unmute'].crop(speaker)) > 1):
        failures.append('Audio did not toggle and restore the speaker icon')
    # The language picker displays a larger copy of the current flag.
    flag = grid.crop((190, 23, 216, 40)).resize((12, 8))
    selected = frames['languages'].crop((16, 240, 49, 262)).resize((12, 8))
    if (difference(grid, frames['languages']) < 20 or difference(flag, selected) > 35 or
            difference(grid, frames['dismiss']) > 2):
        failures.append('Flag did not open and dismiss the language picker')
    # Back returns to Stories with the single Mowgli book on the Chapters tab.
    book = frames['stories'].crop((26, 184, 386, 418)).resize((24, 16))
    if difference(book, covers[0].resize(book.size)) > 15:
        failures.append('Back did not return to the Mowgli shelf')
    if failures:
        raise SystemExit('\n'.join(failures))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package', type=Path, default=APP / 'build/jungle-portrait')
    verify(capture(parser.parse_args().package.resolve()))
