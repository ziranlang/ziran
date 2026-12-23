"""Check that GTK's controls stay readable in an app whose mode isn't the desktop's.

Run: python3 tests/ui/gtk_scheme.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from accent_ink import Samples, drawn, luminance
from button_tones import pixels
from snackbar import BUILD, ROOT

THEMES = ('Adwaita', 0), ('Adwaita', 1), ('Adwaita-dark', 0), ('HighContrast', 0)


class Scheme(Samples):
    title, size = 'App scheme', (320, 300)


def check(image, display, theme, dark, shots):
    with tempfile.TemporaryDirectory(prefix='scheme-window-') as directory:
        window = Scheme(image, display, directory, theme, dark)
        try:
            window.shot(shots, f'{theme}-{dark}.png')
            night = theme != 'Adwaita-dark' and not dark
            seen = {}
            for name, (x, y, width, height) in list(window.state().items())[1:]:
                area = x + 6, y + 6, width - 12, height - 12
                window.until(lambda: drawn(window, *area) > 1.2)
                seen[name] = round(drawn(window, *area), 1)
                assert seen[name] >= 4.5, (theme, dark, name, seen)
                face = luminance(pixels(window, x + 4, y + height / 2, 1, 1)[0])
                assert (face < 0.18) == night, (theme, dark, name, face)
            print('PASS', theme, dark, 'dark' if night else 'light', 'app', seen)
        finally:
            window.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep screenshots in this directory')
    options = parser.parse_args()
    display = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', display, '-screen', '0', '1024x900x24', '-noreset',
                               '-nolisten', 'tcp'],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        with tempfile.TemporaryDirectory(prefix='scheme-') as temporary:
            image = Path(temporary) / 'scheme.zx'
            subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / 'tests/ui/gtk_scheme.tsx',
                            '-o', image], cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)},
                           check=True)
            for theme, dark in THEMES:
                check(image, display, theme, dark, options.shots)
    finally:
        server.terminate()
        server.wait(10)
