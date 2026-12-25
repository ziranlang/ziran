"""Check that controls and text elements can stand directly in a window.

Run: python3 tests/ui/window_children.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from snackbar import BUILD, ROOT, Window


class Children(Window):
    def __init__(self, image, display, directory):
        super().__init__(image, display, directory, (420, 460), 'Window children')

    def state(self):
        if 'ready' not in self.log.read_text().split():
            return {}
        boxes = re.findall(r'^sample (\S+)=(\S+)$', self.log.read_text(), re.M)
        return {'view': (420, 460),
                **{name: tuple(map(float, box.split(','))) for name, box in boxes}}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep screenshots in this directory')
    options = parser.parse_args()
    display = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', display, '-screen', '0', '1024x900x24', '-nolisten', 'tcp'],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        with tempfile.TemporaryDirectory(prefix='window-children-') as temporary:
            image = Path(temporary) / 'children.zx'
            subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / 'tests/ui/window_children.tsx',
                            '-o', image], cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)},
                           check=True)
            window = Children(image, display, temporary)
            try:
                wm_class = subprocess.check_output(
                    ['xprop', '-id', window.id, 'WM_CLASS'], env=window.env, text=True)
                assert wm_class.strip() == 'WM_CLASS(STRING) = "window-children", "window-children"', wm_class
                window.shot(options.shots, 'window-children.png')
                boxes = list(window.state().values())[1:]
                assert len(boxes) == 5 and all(box[2] and box[3] for box in boxes), boxes
                for (_, above, _, height), (_, y, _, _) in zip(boxes, boxes[1:]):
                    assert y >= above + height - 0.5, boxes
                print('PASS controls and text elements directly in a window', boxes)
            finally:
                window.close()
    finally:
        server.terminate()
        server.wait(10)
