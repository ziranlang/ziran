"""Check that a style object draws the same as the same styles written as CSS text.

Run: python3 tests/ui/style_objects.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from snackbar import BUILD, ROOT, Window

SIZE = 400, 260


class Styles(Window):
    def __init__(self, image, display, directory):
        super().__init__(image, display, directory, SIZE, 'Style objects')

    def state(self):
        if 'ready' not in self.log.read_text().split():
            return {}
        boxes = re.findall(r'^sample (\S+)=(\S+)$', self.log.read_text(), re.M)
        return {'view': SIZE, **dict(boxes)}

    def half(self, x):
        return subprocess.run(['import', '-window', self.id, '-crop', f'200x260+{x}+0', '+repage',
                               '-depth', '8', 'rgb:-'], env=self.env, capture_output=True,
                              check=True).stdout


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep screenshots in this directory')
    options = parser.parse_args()
    display = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', display, '-screen', '0', '1024x900x24', '-nolisten', 'tcp'],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        with tempfile.TemporaryDirectory(prefix='style-objects-') as temporary:
            image = Path(temporary) / 'styles.zx'
            subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / 'tests/ui/style_objects.tsx',
                            '-o', image], cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)},
                           check=True)
            window = Styles(image, display, temporary)
            try:
                window.until(lambda: len(set(window.half(0))) > 8)
                window.shot(options.shots, 'style-objects.png')
                state = window.state()
                for part in 'box', 'row', 'live':
                    assert state[f'object-{part}'] == state[f'text-{part}'], (part, state)
                assert state['object-live'].split(',')[2] == '90', state
                assert window.half(0) == window.half(200), 'the halves draw differently'
                print('PASS style objects draw like CSS text', state)
            finally:
                window.close()
    finally:
        server.terminate()
        server.wait(10)
