"""Read the fill of colored filled buttons under GTK themes on a private display.

Run: python3 tests/ui/button_tones.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from accent_ink import Samples
from snackbar import BUILD, ROOT

SIZE = 300, 520
# The main colors of Material UI's light and dark palettes.
FILLS = (
    {'secondary': '9C27B0', 'warning': 'ED6C02', 'success': '2E7D32'},
    {'secondary': 'CE93D8', 'warning': 'FFA726', 'success': '66BB6A'},
)
OWN = {'inline': '123456', 'own': '6A1B9A'}


class Tones(Samples):
    title, size = 'Button tones', SIZE


def pixels(window, x, y, width, height):
    area = f'{int(width)}x{int(height)}+{int(x)}+{int(y)}'
    text = subprocess.run(['import', '-window', window.id, '-crop', area, '-depth', '8', 'txt:-'],
                          env=window.env, capture_output=True, text=True, check=True).stdout
    return re.findall(r'#([0-9A-F]{6})', text)


def check(image, display, dark, shots):
    with tempfile.TemporaryDirectory(prefix='tones-window-') as directory:
        window = Tones(image, display, directory, 'Adwaita', dark)
        try:
            state = window.state()
            expected = {**FILLS[dark], **OWN}

            def fills():
                # Beside the label, where only the button itself is drawn.
                return {name: pixels(window, state[name][0] + 6,
                                     state[name][1] + state[name][3] / 2, 1, 1)[0]
                        for name in [*expected, 'primary', 'error', 'disabled']}

            window.until(lambda: fills()['warning'] == expected['warning'])
            window.shot(shots, f'tones-{dark}.png')
            seen = fills()
            assert expected.items() <= seen.items(), (dark, seen, expected)
            # The theme draws the accent and its own red. A disabled button has no tone.
            assert seen['primary'] not in expected.values(), seen
            red, green, blue = (int(seen['error'][at:at + 2], 16) for at in (0, 2, 4))
            assert red > 2.5 * max(green, blue), seen
            assert seen['disabled'] != seen['error'], seen
            for name, ink in {'error': 'FFFFFF', 'warning': ('FFFFFF', '211605')[dark]}.items():
                x, y, width, height = state[name]
                label = pixels(window, x + 6, y + 6, width - 12, height - 12)
                assert ink in label, (dark, name, sorted(set(label)))
            print('PASS', 'dark' if dark else 'light', seen)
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
        with tempfile.TemporaryDirectory(prefix='tones-') as temporary:
            image = Path(temporary) / 'tones.zx'
            subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / 'tests/ui/button_tones.tsx',
                            '-o', image], cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)},
                           check=True)
            for dark in (0, 1):
                check(image, display, dark, options.shots)
    finally:
        server.terminate()
        server.wait(10)
