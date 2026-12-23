"""Check the look of the elements of an HTML page, with Chromium as the reference.

Every line of tests/ui/page_look.html stands in a row of its own. In each row the text must
begin and end where Chromium's does, be as high and have the same average color, which also
tells a bold or marked text from a plain one.
Run: python3 tests/ui/page_look.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time

from box_shadows import RUNNER, in_chromium, pixels, private_display
from snackbar import BUILD, ROOT

PAGES = ROOT / 'tests/ui'
ROW, WIDTH = 46, 480


def in_window(image, picture, env, size):
    """Picture the window of IMAGE once it has SIZE and shows the same twice."""
    window = subprocess.Popen(['timeout', '60', RUNNER, image], env=env)
    try:
        end, last = time.monotonic() + 20, None
        while time.monotonic() < end:
            time.sleep(.2)
            found = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', '^Page '], env=env,
                                   capture_output=True, text=True).stdout.split()
            if not found:
                continue
            subprocess.run(['xdotool', 'windowmove', found[-1], '0', '0', 'windowsize', found[-1],
                            *map(str, size)], env=env, check=True)
            subprocess.run(['import', '-window', found[-1], picture], env=env, check=True)
            shape = subprocess.run(['identify', '-format', '%w %h %k', picture], env=env,
                                   capture_output=True, text=True).stdout.split()
            now = picture.read_bytes()
            if shape[:2] == [str(part) for part in size] and int(shape[2]) > 1 and now == last:
                return
            last = now
        raise AssertionError('the page did not come up')
    finally:
        window.terminate()
        window.wait(10)


def row(raw, number):
    """The edges of what is drawn in a row and its average color."""
    lines = [raw[3 * y * WIDTH:3 * (y + 1) * WIDTH] for y in range(number * ROW, (number + 1) * ROW)]
    points = [(x, y) for y, line in enumerate(lines) for x in range(WIDTH)
              if min(line[3 * x:3 * x + 3]) < 160]
    assert points, f'row {number} is empty'
    left, right = min(x for x, _ in points), max(x for x, _ in points)
    top, bottom = min(y for _, y in points), max(y for _, y in points)
    area = (right - left + 1) * (bottom - top + 1)
    color = [sum(line[3 * x + part] for line in lines[top:bottom + 1]
                 for x in range(left, right + 1)) / area for part in range(3)]
    return (left, right, top, bottom), color


def pictures(name, page, size, env, shots):
    """The pixels of PAGE in Chromium and in a window."""
    with tempfile.TemporaryDirectory(prefix='page-look-') as directory:
        folder = Path(directory)
        shots = shots or folder
        shots.mkdir(parents=True, exist_ok=True)
        source = folder / 'page.html'
        source.write_text(page)
        subprocess.run([BUILD / 'ziran-compile', 'build', source, '-o', folder / 'page.zx'], cwd=ROOT,
                       env=env, capture_output=True, check=True)
        wanted, got = shots / f'{name}-chromium.png', shots / f'{name}-ziran.png'
        in_chromium(source, wanted, directory, env, 1, size)
        in_window(folder / 'page.zx', got, env, size)
        return pixels(wanted, 1, size), pixels(got, 1, size)


def look(env, shots):
    names = []

    def placed(match):
        names.append(match[0])
        return f'<div style="top: {ROW * (len(names) - 1)}px"{match[1]}>'

    page = re.sub(r'<div([^>]*)>', placed, (PAGES / 'page_look.html').read_text())
    rows = [' '.join(re.sub(r'<[^>]*>', '', text).split())
            for text in re.findall(r'<div.*?</div>', page, re.S)]
    wanted, got = pictures('look', page, (WIDTH, ROW * len(names)), env, shots)
    wrong = []
    for number, text in enumerate(rows):
        (edges, color), (ours, our_color) = row(wanted, number), row(got, number)
        # Letters keep to whole pixels here, so a longer text may end a little elsewhere.
        spare = 2 + (edges[1] - edges[0]) // 50
        if (max(abs(a - b) for a, b in zip(edges, ours)) > spare
                or max(abs(a - b) for a, b in zip(color, our_color)) > 12):
            wrong.append(f'{text}: {ours} {[round(c) for c in our_color]}, '
                         f'Chromium {edges} {[round(c) for c in color]}')
    assert not wrong, f'{len(wrong)} of {len(rows)} rows differ\n' + '\n'.join(wrong)
    print(f'PASS {len(rows)} rows of a page look as in Chromium')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', type=Path, help='Keep the pictures in this directory')
    options = parser.parse_args()
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    with private_display() as env['DISPLAY']:
        look(env, options.shots)


if __name__ == '__main__':
    main()
