"""Check where the lines of a text start and end and where br breaks them, as in Chromium.

Run: python3 tests/ui/line_ends.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from box_shadows import in_chromium, in_window, pixels, private_display
from snackbar import BUILD, ROOT

PAGES = {'Line ends': 'line_ends.tsx', 'Line breaks': 'br.tsx'}
OLD = 'display: -webkit-box; -webkit-box-orient: vertical; overflow: hidden; -webkit-line-clamp:'
SIZE = 600, 820
LINE, WIDTH, HEIGHT = 20, 190, 95


def lines(raw, left, top):
    """The first and last column with ink in each line's height, or None."""
    found = []

    def dark(x, y):
        at = 3 * ((top + y) * SIZE[0] + left - 5 + x)
        return min(raw[at:at + 3]) < 128

    for first in range(0, HEIGHT // LINE * LINE, LINE):
        ink = [x for x in range(WIDTH) if any(dark(x, first + y) for y in range(LINE))]
        found.append((ink[0], ink[-1]) if ink else None)
    return found


def compare(title, source, pictures, directory, env):
    """Return how many boxes of a page there are, and how many differ."""
    # As in JSX, a line break with the spaces around it only separates words.
    markup = re.search(r'<main.*</main>', source.read_text(), re.S)[0]
    markup = re.sub(r'(?<=>)\s*\n\s*|\s*\n\s*(?=<)', '', markup)
    markup = re.sub(r'\s*\n\s*', ' ', markup).replace('{" "}', ' ')
    boxes = re.findall(r'<div style="position: absolute; left: (\d+)px; top: (\d+)px;'
                       r' width: 170px;? ?([^"]*)">(.*?)</div>(?=<div style="position|</main>)', markup)
    page, image = Path(directory) / 'page.html', Path(directory) / 'page.zx'
    text = re.sub(r'\{"(.*?)"\}', lambda found: found[1].replace('\\n', '\n'), markup)
    page.write_text('<!doctype html><body style="margin: 0">' + text.replace('; line-clamp:', '; ' + OLD))
    subprocess.run([BUILD / 'ziran-compile', 'build', source, '-o', image], cwd=ROOT, env=env,
                   capture_output=True, check=True)
    ours, theirs = (pictures / f'{source.stem}-{name}.png' for name in ('window', 'chromium'))
    in_chromium(page, theirs, directory, env, 1, SIZE)
    in_window(image, ours, env, title)
    ours, theirs = (pixels(picture, 1, SIZE) for picture in (ours, theirs))
    wrong = 0
    for left, top, style, body in boxes:
        got, wanted = (lines(raw, int(left), int(top)) for raw in (ours, theirs))
        fault = any((a is None) != (b is None) or a and max(abs(a[i] - b[i]) for i in (0, 1)) > 1
                    for a, b in zip(got, wanted))
        wrong += fault
        print('FAIL' if fault else 'ok', style, body, *(['\n  ', got, '\n  ', wanted] if fault else []))
    assert boxes, 'the page has no boxes'
    return len(boxes), wrong


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep the pictures in this directory')
    options = parser.parse_args()
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    with tempfile.TemporaryDirectory(prefix='lines-') as directory, private_display() as env['DISPLAY']:
        pictures = Path(options.shots or directory)
        found = [compare(title, ROOT / 'tests/ui' / name, pictures, directory, env)
                 for title, name in PAGES.items()]
    boxes, wrong = (sum(column) for column in zip(*found))
    assert not wrong, f'{wrong} of {boxes} boxes differ from Chromium'
    print(f'PASS the lines of {boxes} boxes start and end where they do in Chromium')


if __name__ == '__main__':
    main()
