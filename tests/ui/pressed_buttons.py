"""Check that pressed buttons stay visible under light and dark GTK themes.

Run: python3 tests/ui/pressed_buttons.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from snackbar import BUILD, ROOT, Window

VARIANTS = ('plain', 'text', 'icon-button', 'outlined', 'tonal', 'filled')


def pixels(window, box, area):
    """Read the colors of an area relative to a button's box."""
    x, y, width, height = area
    output = subprocess.run(['import', '-window', window.id, '-crop',
                             f'{width}x{height}+{int(box[0]) + x}+{int(box[1]) + y}',
                             '-colorspace', 'sRGB', '-depth', '8', 'rgb:-'],
                            env=window.env, capture_output=True, check=True).stdout
    return [tuple(output[index:index + 3]) for index in range(0, len(output), 3)]


def luminance(color):
    values = [value / 255 for value in color]
    red, green, blue = (value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4
                        for value in values)
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def contrast(first, second):
    high, low = sorted((luminance(first), luminance(second)), reverse=True)
    return (high + 0.05) / (low + 0.05)


def check(image, display, theme, shots):
    with tempfile.TemporaryDirectory(prefix='pressed-') as directory:
        os.environ['GTK_THEME'] = theme
        window = Window(image, display, directory, (400, 500), 'Pressed buttons')
        try:
            window.until(lambda: 'filled-pressed' in window.state())
            window.tool('mousemove', '--window', window.id, '300', '450')
            window.shot(shots or directory, f'pressed-{theme.replace(":", "-")}.png')
            page = pixels(window, (300, 450), (0, 0, 1, 1))[0]
            for variant in VARIANTS:
                box = window.state()[f'{variant}-pressed']
                face = pixels(window, box, (5, int(box[3] / 2), 1, 1))[0]
                icon = pixels(window, box, (int(box[2] / 2) - 1, int(box[3] / 2) - 3, 1, 1))[0]
                assert contrast(icon, face) >= 3, (theme, variant, 'icon', icon, face)
                assert face != page, (theme, variant, 'background', face, page)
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
        with tempfile.TemporaryDirectory(prefix='pressed-') as temporary:
            image = Path(temporary) / 'pressed.zx'
            subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / 'tests/ui/pressed_buttons.tsx',
                            '-o', image], cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)},
                           check=True)
            for theme in ('Adwaita', 'Adwaita:dark'):
                check(image, display, theme, options.shots)
                print(f'{theme}: pressed buttons paint their background and icon')
    finally:
        server.terminate()
        server.wait(10)
