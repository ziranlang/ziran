"""Check lists, text areas and details elements, with Chromium as the reference.

Run: python3 tests/ui/page_parts.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from box_shadows import RUNNER, in_chromium, pixels, private_display
from snackbar import BUILD, ROOT

SOURCE = ROOT / 'tests/ui/page_parts.tsx'
SIZE = 600, 600
LINE = 20
# What is done in the window, which of the details elements are open after it, and which
# events come of it. Chromium also sends one for an element that is open from the start.
# The last three share a name, so only one of them is open.
STEPS = [('nothing', [], (0, 1, 0, 0), ['second closed open true true']),
         ('a click on the first summary', ['mousemove', '60', '20', 'click', '1'], (1, 1, 0, 0),
          ['first closed open true true']),
         ('space', ['key', 'space'], (0, 1, 0, 0), ['first open closed false false']),
         ('Enter', ['key', 'Return'], (1, 1, 0, 0), ['first closed open true true']),
         ('Tab and Enter', ['key', 'Tab', 'key', 'Return'], (1, 0, 0, 0),
          ['second open closed false false']),
         ('space again', ['key', 'space'], (1, 1, 0, 0), ['second closed open true true']),
         ('Enter on a summary behind the text', ['key', 'Tab', 'key', 'Return'], (1, 0, 1, 0),
          ['third closed open true true', 'second open closed false false']),
         ('a click on details without a summary', ['mousemove', '60', '160', 'click', '1'],
          (1, 0, 0, 1), ['fourth closed open true true', 'third open closed false false'])]


def lines(raw):
    """The first and last column with ink and the color at the right in each line's height."""
    found = []
    for top in range(10, SIZE[1] - LINE, LINE):
        rows = [raw[3 * y * SIZE[0]:3 * (y + 1) * SIZE[0]] for y in range(top, top + LINE)]
        ink = [x for x in range(SIZE[0]) if any(max(row[3 * x:3 * x + 3]) < 128 for row in rows)]
        found.append((ink[0] if ink else 0, ink[-1] if ink else 0,
                      *(row[3 * 290:3 * 291].hex() for row in rows[::LINE - 1])))
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep the pictures in this directory')
    options = parser.parse_args()
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    source = SOURCE.read_text()
    css = ''.join(re.findall(r'"(.*?)"', source.split('const css =')[1].split(';\n\n')[0]))
    markup = re.sub(r'=\{(\d+)\}', r'="\1"', re.search(r'<main>.*</main>', source, re.S)[0])
    markup = re.sub(r'<details.*?>', '<details>', markup)
    with tempfile.TemporaryDirectory(prefix='page-parts-') as directory:
        pictures, image = Path(options.shots or directory), Path(directory) / 'page.zx'
        subprocess.run([BUILD / 'ziran-compile', 'build', SOURCE, '-o', image], cwd=ROOT, env=env,
                       capture_output=True, check=True)
        wanted = {}
        with private_display() as env['DISPLAY']:
            for opened in sorted({step[2] for step in STEPS}):
                states = iter(opened)
                page = Path(directory) / 'page.html'
                page.write_text(f'<!doctype html><style>{css}</style><body style="margin: 0">' + re.sub(
                    '<details>', lambda _: '<details open>' if next(states) else '<details>', markup))
                picture = pictures / ('chromium-%d%d%d%d.png' % opened)
                in_chromium(page, picture, directory, env, 1, SIZE)
                wanted[opened] = lines(pixels(picture, 1, SIZE))
            window = subprocess.Popen(['timeout', '60', 'stdbuf', '-oL', RUNNER, image], env=env,
                                      text=True, stdout=subprocess.PIPE)
            try:
                told = []
                for line in window.stdout:
                    if line == 'ready\n':
                        break
                    told.append(line.strip())
                for number, (name, input_, opened, _) in enumerate(STEPS):
                    if input_:
                        subprocess.run(['xdotool', *input_], env=env, check=True)
                    picture = pictures / f'window-{number}.png'
                    for _ in range(50):
                        subprocess.run(['import', '-window', 'root', picture], env=env, check=True)
                        got = lines(pixels(picture, 1, SIZE))
                        wrong = [(i, a, b) for i, (a, b) in enumerate(zip(got, wanted[opened]))
                                 if a[2:] != b[2:] or max(abs(a[k] - b[k]) for k in (0, 1)) > 2]
                        if not wrong:
                            break
                    assert not wrong, f'after {name}, line, window, Chromium: {wrong}'
                    print('ok after', name)
            finally:
                window.terminate()
                told += window.communicate(timeout=10)[0].split('\n')[:-1]
    events = [event for step in STEPS for event in step[3]]
    assert told == events, f'events, window: {told}, Chromium: {events}'
    print(f'PASS lists, text areas and details look and tell as in Chromium after {len(STEPS)} steps')


if __name__ == '__main__':
    main()
