"""Read the switch, slider, progress bar, field and red button that a GTK theme draws.

modules/theme/tests/controls.c compares each part with GTK's own widget; this checks that
a window uses them. Run: python3 tests/ui/gtk_controls.py [--shots DIRECTORY]. Set ZIRAN_RUN
to use another runner.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from button_tones import Tones, pixels
from snackbar import BUILD, ROOT

# Adwaita and its dark variant: the switch, the sliders and bars, and the text of fields.
SWITCHES, ACCENTS, TEXTS = ('3584E4', '1B6ACB'), ('3584E4', '15539E'), ('000000', 'FFFFFF')


class Controls(Tones):
    title, size = 'GTK controls', (320, 300)


def check(image, display, dark, shots):
    with tempfile.TemporaryDirectory(prefix='controls-window-') as directory:
        window = Controls(image, display, directory, 'Adwaita', dark)
        try:
            state = window.state()

            def color(name, x):
                left, top, _, height = state[name]
                return pixels(window, left + x, top + height / 2, 1, 1)[0]

            on, accent = SWITCHES[dark], ACCENTS[dark]
            window.until(lambda: color('switch', 8) == on)
            window.shot(shots, f'controls-{dark}.png')
            assert state['switch'][2:] == (50, 26), state
            assert state['progress'][2] == 200, state
            assert state['meter'][2] == 64, state
            assert color('slider', 30) == color('progress', 30) == accent
            assert color('slider', state['slider'][2] - 30) != accent
            red, green, blue = (int(color('error', 6)[at:at + 2], 16) for at in (0, 2, 4))
            assert red > 2.5 * max(green, blue), (red, green, blue)
            x, y, width, height = state['field']
            inside = set(pixels(window, x + 6, y + 6, width - 12, height - 12))
            assert len(inside) > 1 and TEXTS[dark] not in inside, inside
            window.click('switch')
            window.until(lambda: on not in (color('switch', 8), color('switch', 42)))
            print('PASS', 'dark' if dark else 'light')
        finally:
            window.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep screenshots in this directory')
    options = parser.parse_args()
    display = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', display, '-screen', '0', '1024x900x24', '-nolisten', 'tcp'],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        with tempfile.TemporaryDirectory(prefix='controls-') as temporary:
            image = Path(temporary) / 'controls.zx'
            subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / 'tests/ui/gtk_controls.tsx',
                            '-o', image], cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)},
                           check=True)
            for dark in (0, 1):
                check(image, display, dark, options.shots)
    finally:
        server.terminate()
        server.wait(10)
