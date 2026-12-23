"""Check the look of the elements of an HTML page, with Chromium as the reference.

Every line of tests/ui/page_look.html stands in a row of its own. In each row the text must
begin and end where Chromium's does, be as high and have the same average color, which also
tells a bold or marked text from a plain one. In tests/ui/page_flow.html every block has a
color of its own and must have its place and size, and in tests/ui/page_inline.html blocks
in links and spans and blocks that are inline. In tests/ui/page_bidi.html every word has a
color, to see the order of words from left to right and from right to left. At last come lines
in several fonts and sizes.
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
ROW, WIDTH, COLUMN = 46, 480, 180
FONTS = ['Times New Roman', 'Arial', 'monospace', 'Noto Sans']
SIZES = [10, 11, 12, 13, 13.333, 14, 15, 16, 17, 18, 20, 22, 24, 28, 32, 40, 64]
BLOCKS = 'h1|h2|h3|p|ul|ol|li|blockquote|div|dl|dt|dd|pre|address|figure'


def in_window(image, picture, env, size):
    """Picture the window of IMAGE once it has SIZE and shows the same for a while."""
    window = subprocess.Popen(['timeout', '60', RUNNER, image], env=env)
    try:
        end, last, same = time.monotonic() + 20, None, 0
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
            same = same + 1 if now == last else 0
            if shape[:2] == [str(part) for part in size] and int(shape[2]) > 1 and same > 2:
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
        # They are hinted, too, and a little darker; bold ones differ by 20.
        spare = 2 + (edges[1] - edges[0]) // 50
        if (max(abs(a - b) for a, b in zip(edges, ours)) > spare
                or max(abs(a - b) for a, b in zip(color, our_color)) > 14):
            wrong.append(f'{text}: {ours} {[round(c) for c in our_color]}, '
                         f'Chromium {edges} {[round(c) for c in color]}')
    assert not wrong, f'{len(wrong)} of {len(rows)} rows differ\n' + '\n'.join(wrong)
    print(f'PASS {len(rows)} rows of a page look as in Chromium')


def ink(number):
    """The color of a block, which nothing else on the page has."""
    return bytes((255, 150 + number % 100, 64 + number // 100))


def places(raw):
    """The box around the pixels of each color of a block."""
    found = {}
    for at in range(0, len(raw), 3):
        color = raw[at:at + 3]
        if color[0] == 255 and color[1] >= 150 and color[2] < 100:
            y, x = divmod(at // 3, WIDTH)
            left, top, right, bottom = found.get(color, (x, y, x, y))
            found[color] = min(left, x), top, max(right, x), y
    return found


def moved(place, ours):
    """Letters keep to whole pixels here, so words in a line move by a few of them."""
    return max(abs(a - b) for a, b in zip(place, ours)) > 5 or abs(
        place[2] - place[0] - ours[2] + ours[0]) > 3


def differs(place, ours, texts):
    """Heights and sides must agree within a pixel. Margins of parts of a pixel are rounded
    here and add up in Chromium, so a block may stand two pixels higher or lower. Blocks as
    wide as their TEXTS may be a little wider or narrower on one side."""
    left, top, right, bottom = (a - b for a, b in zip(place, ours))
    wide = texts and 1 + (place[2] - place[0]) // 50
    sides = sorted((abs(left), abs(right)))
    return sides[0] > 1 or sides[1] > 1 + wide or abs(bottom - top) > 1 or abs(top) > 2


def flow(env, shots, name, height, texts=False, words=None):
    names = []

    def colored(match):
        names.append(match[0])
        rest, style = match[2] or '', f'background: #{ink(len(names)).hex()}'
        if 'style="' in rest:
            return f'<{match[1]}' + rest.replace('style="', f'style="{style}; ') + '>'
        return f'<{match[1]} style="{style}"{rest}>'

    page = re.sub(rf'<({words or BLOCKS})( [^>]*)?>', colored, (PAGES / f'page_{name}.html').read_text())
    wanted, got = map(places, pictures(name, page, (WIDTH, height), env, shots))
    wrong = []
    for number, tag in enumerate(names, 1):
        place, ours = wanted.get(ink(number)), got.get(ink(number))
        if place != ours and (not place or not ours or (
                moved(place, ours) if words else differs(place, ours, texts))):
            wrong.append(f'{number} {tag}: {ours}, Chromium {place}')
    assert not wrong, f'{len(wrong)} of {len(names)} blocks differ\n' + '\n'.join(wrong)
    print(f'PASS {name}: {len(names)} {"words" if words else "blocks"} of a page stand where '
          'Chromium puts them')


def line_boxes(raw, size, column):
    """The height of each block in a column and how far below its top the letters stand."""
    width, height = size
    found, last, start, dark = [], None, 0, 0
    for y in range(height):
        line = raw[3 * (y * width + column * COLUMN):3 * (y * width + (column + 1) * COLUMN)]
        if line[-3:] != last:
            if last:
                found.append((y - start, dark - start))
            last, start, dark = line[-3:], y, y
        if min(line) < 110:
            dark = y
    return found


def lines(env, shots):
    """Lines without a height of their own, in several fonts and in every size."""
    text = 'H<small>H</small><big>H</big><code>H</code>'
    size, columns = (COLUMN * (len(FONTS) + 1), 1000), []
    for font, letters in [(font, 'H') for font in FONTS] + [('Times New Roman', text)]:
        blocks = ''.join(f'<p style="font: {points}px {font}; background: {color}">{letters}</p>'
                         for points, color in zip(SIZES, ['#fdd', '#dfd'] * len(SIZES)))
        columns.append(f'<div style="position: absolute; top: 0; left: {len(columns) * COLUMN}px; '
                       f'width: {COLUMN}px">{blocks}</div>')
    page = ('<!DOCTYPE html><title>Page lines</title><style>body, p { margin: 0 }</style>'
            + ''.join(columns))
    wanted, got = pictures('lines', page, size, env, shots)
    wrong = []
    for column, font in enumerate([*FONTS, 'several in one']):
        pairs = zip(SIZES, line_boxes(wanted, size, column), line_boxes(got, size, column), strict=True)
        wrong += [f'{font} at {points}px: {ours}, Chromium {place}'
                  for points, place, ours in pairs if place != ours]
    assert not wrong, f'{len(wrong)} lines differ\n' + '\n'.join(wrong)
    print(f'PASS {len(columns) * len(SIZES)} lines are as high and their letters stand as in Chromium')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', type=Path, help='Keep the pictures in this directory')
    options = parser.parse_args()
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    with private_display('1280x2000') as env['DISPLAY']:
        look(env, options.shots)
        flow(env, options.shots, 'flow', 1900)
        flow(env, options.shots, 'inline', 700, texts=True)
        flow(env, options.shots, 'rtl', 700, texts=True)
        flow(env, options.shots, 'placed', 760)
        flow(env, options.shots, 'bidi', 900, words='b|i|bdi')
        lines(env, options.shots)


if __name__ == '__main__':
    main()
