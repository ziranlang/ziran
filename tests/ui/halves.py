"""Draw a page whose two halves must look the same, on a private display."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from snackbar import BUILD, ROOT, Window


class Halves(Window):
    def __init__(self, image, display, directory, size, title):
        self.size = size
        super().__init__(image, display, directory, size, title)

    def state(self):
        if 'ready' not in self.log.read_text().split():
            return {}
        boxes = re.findall(r'^sample (\S+)=(\S+)$', self.log.read_text(), re.M)
        return {'view': self.size, **dict(boxes)}

    def half(self, x):
        width, height = self.size
        return subprocess.run(['import', '-window', self.id, '-crop',
                               f'{width // 2}x{height}+{x}+0', '+repage', '-depth', '8', 'rgb:-'],
                              env=self.env, capture_output=True, check=True).stdout


def compare(name, title, size, description, check=lambda state: None):
    """The page prints `sample LEFT-part=x,y,w,h` and `sample RIGHT-part=…`, then `ready`."""
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument('--shots', help='Keep screenshots in this directory')
    options = parser.parse_args()
    display = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', display, '-screen', '0', '1024x900x24', '-nolisten', 'tcp'],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        with tempfile.TemporaryDirectory(prefix='halves-') as temporary:
            image = Path(temporary) / 'page.zx'
            subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / f'tests/ui/{name}.tsx',
                            '-o', image], cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)},
                           check=True)
            window = Halves(image, display, temporary, size, title)
            try:
                window.until(lambda: len(set(window.half(0))) > 8)
                window.shot(options.shots, f'{name.replace("_", "-")}.png')
                state = window.state()
                parts = {}
                for key, box in state.items():
                    if key != 'view':
                        parts.setdefault(key.split('-', 1)[1], []).append(box)
                assert parts and all(len(boxes) == 2 for boxes in parts.values()), state
                for part, (left, right) in parts.items():
                    assert left == right, (part, left, right)
                check(state)
                # Round corners may be one step lighter or darker at another x.
                pixels = zip(window.half(0), window.half(size[0] // 2))
                assert all(abs(a - b) <= 2 for a, b in pixels), 'the halves draw differently'
                print('PASS', title, parts)
            finally:
                window.close()
    finally:
        server.terminate()
        server.wait(10)
