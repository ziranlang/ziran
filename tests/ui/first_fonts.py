"""Check that text has its place from the first picture on, in the fonts a page names itself.

The left half of tests/ui/first_fonts.tsx is there when the window opens. A click adds the same
text on the right, which is laid out when the fonts are long known: both must look the same, and
nothing may move on the left. The same after other fonts and after another scale of the display.
Run: python3 tests/ui/first_fonts.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
The page in a browser: tests/ui/first_fonts_browser.mjs.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile
import time

from display_scale import Desktop, Window, env, private_display
from snackbar import BUILD, ROOT

HALF, HEIGHT = 320, 320


def halves(window, path, scale):
    time.sleep(0.4)
    picture = window.shot(path)
    width, rows = int(HALF * scale), range(int(HEIGHT * scale))
    lines = [picture.data[3 * y * picture.width:3 * (y + 1) * picture.width] for y in rows]
    return [b''.join(line[3 * at:3 * (at + width)] for line in lines) for at in (0, width)]


def click(window, x, scale):
    window.tool('mousemove', '--window', window.id, int(x * scale), int(340 * scale), 'click', '1')


def check(window, shots, name, scale):
    """The left half before and after the click, and the right half."""
    before = halves(window, f'{shots}/{name}-first.png', scale)
    click(window, 20, scale)
    left, right = halves(window, f'{shots}/{name}-both.png', scale)
    assert before[0] != before[1], (name, 'an empty page')
    assert left == before[0], (name, 'the text moved after a click')
    assert left == right, (name, 'the first text differs from the later one')
    click(window, 20, scale)
    print(f'PASS {name}')
    return left


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', type=Path)
    shots = parser.parse_args().shots
    with tempfile.TemporaryDirectory(prefix='first-fonts-') as directory:
        image = f'{directory}/fonts.zx'
        subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / 'tests/ui/first_fonts.tsx', '-o',
                        image], env=env, check=True, stdout=subprocess.DEVNULL)
        with private_display(), Window(image, directory, title='First fonts') as window:
            looks = [check(window, shots or directory, 'opened', 1)]
            for name in ('other-fonts', 'missing-font'):
                click(window, 60, 1)
                looks.append(check(window, shots or directory, name, 1))
            assert len(set(looks)) == 3, 'the fonts did not change'
            click(window, 60, 1)
            desktop = Desktop(env['DISPLAY'])
            for dpi in (144, 96):
                desktop.publish(dpi=dpi)
                window.until(lambda: window.size() == (640 * dpi // 96, 360 * dpi // 96))
                check(window, shots or directory, f'{dpi}-dpi', dpi / 96)
            desktop.close()


if __name__ == '__main__':
    main()
