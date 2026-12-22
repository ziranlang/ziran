"""Check accent-colored text under real GTK themes on a private display.

Run: python3 tests/ui/accent_ink.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from snackbar import BUILD, ROOT, Window

THEMES = ('Adwaita', 0), ('Adwaita', 1), ('HighContrast', 0), ('HighContrastInverse', 0)


class Samples(Window):
    title, size = 'Accent check', (420, 460)

    def __init__(self, image, display, directory, theme, dark):
        settings = Path(directory) / 'gtk-3.0/settings.ini'
        settings.parent.mkdir()
        settings.write_text(f'[Settings]\ngtk-theme-name={theme}\n'
                            f'gtk-application-prefer-dark-theme={dark}\n')
        os.environ.update(XDG_CONFIG_HOME=str(directory), GSETTINGS_BACKEND='memory')
        os.environ.pop('GTK_THEME', None)
        super().__init__(image, display, directory, self.size, self.title)

    def state(self):
        if 'ready' not in self.log.read_text().split():
            return {}
        boxes = re.findall(r'^sample (\S+)=(\S+)$', self.log.read_text(), re.M)
        return {'view': self.size,
                **{name: tuple(map(float, box.split(','))) for name, box in boxes}}


def luminance(color):
    channels = [int(color[at:at + 2], 16) / 255 for at in (0, 2, 4)]
    return sum(weight * (c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
               for weight, c in zip((0.2126, 0.7152, 0.0722), channels))


def drawn(window, x, y, width, height):
    """Return the WCAG contrast between an area's lightest and darkest pixels."""
    assert width > 20 and height > 10, (x, y, width, height)
    area = f'{int(width)}x{int(height)}+{int(x)}+{int(y)}'
    pixels = subprocess.run(['import', '-window', window.id, '-crop', area, '-depth', '8',
                             'txt:-'], env=window.env, capture_output=True, text=True,
                            check=True).stdout
    levels = sorted(map(luminance, set(re.findall(r'#([0-9A-F]{6})', pixels))))
    return (levels[-1] + 0.05) / (levels[0] + 0.05)


def check(image, display, theme, dark, shots):
    with tempfile.TemporaryDirectory(prefix='accent-window-') as directory:
        window = Samples(image, display, directory, theme, dark)
        try:
            window.shot(shots, f'{theme}-{dark}.png')
            ratios = {}
            for name, (x, y, width, height) in list(window.state().items())[1:]:
                # Stay inside the frame, where only the background and the text are drawn.
                pad = 0 if name in ('link', 'on-surface', 'step') else 6
                area = x + pad, y + pad, width - 2 * pad, height - 2 * pad
                # Layout is ready before the first picture: wait until any text is drawn.
                window.until(lambda: drawn(window, *area) > 1.2)
                ratio = drawn(window, *area)
                ratios[name] = round(ratio, 2)
                # GTK picks both colors of a selected row itself.
                assert ratio >= (3 if name == 'selected' else 4.5), (theme, name, ratio)
            line = re.search(r'^theme .*$', window.log.read_text(), re.M)[0]
            assert ('contrast=true' in line) == theme.startswith('HighContrast'), line
            print(line, ratios)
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
        with tempfile.TemporaryDirectory(prefix='accent-') as temporary:
            image = Path(temporary) / 'accent.zx'
            subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / 'tests/ui/accent_ink.tsx',
                            '-o', image], cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)},
                           check=True)
            for name, dark in THEMES:
                check(image, display, name, dark, options.shots)
    finally:
        server.terminate()
        server.wait(10)
