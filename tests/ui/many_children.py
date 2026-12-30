"""Check views with many children on a private display.

many_children.tsx puts 5,000 buttons, boxes and pictures into one element: all are
laid out in their rows, and the last button takes a click. overflow_children.tsx has
more elements than a view can hold (65,536): the app keeps running, shows the first
ones, leaves out the rest and says so once.

Run: python3 tests/ui/many_children.py. Set ZIRAN_RUN to use another runner.
"""
import os
from pathlib import Path
import re
import subprocess
import tempfile

from snackbar import BUILD, ROOT, Window


class Samples(Window):
    def state(self):
        log = self.log.read_text()
        if 'ready' not in log.split():
            return {}
        boxes = re.findall(r'^sample (\S+)=(\S+)$', log, re.M)
        missing = re.findall(r'^missing (\S+)$', log, re.M)
        return {'view': self.size, **{name: tuple(map(float, box.split(','))) for name, box in boxes},
                **{name: None for name in missing}}

    def __init__(self, image, display, directory, size, title):
        self.size = size
        super().__init__(image, display, directory, size, title)


def build(name, directory):
    image = Path(directory) / (name + '.zx')
    subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / 'tests/ui' / (name + '.tsx'),
                    '-o', image], cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)},
                   check=True)
    return image


def many(display):
    with tempfile.TemporaryDirectory(prefix='many-children-') as temporary:
        window = Samples(build('many_children', temporary), display, temporary, (800, 400),
                         'Many children')
        try:
            boxes = window.state()
            x0, y0 = boxes['b0'][:2]
            for name, box in boxes.items():
                if name == 'view':
                    continue
                assert box, (name, boxes)
                index = int(name[1:])
                assert box[2:] == (8, 8), (name, box)
                assert (box[0] - x0, box[1] - y0) == (index % 100 * 8, index // 100 * 8), (name, box)
            window.click('b4998')
            window.until(lambda: 'clicked 4998' in window.log.read_text())
            assert 'ziran UI' not in window.log.read_text(), window.log.read_text()
            print('PASS 5000 children of one element laid out, last button clicked')
        finally:
            window.close()


def overflow(display):
    with tempfile.TemporaryDirectory(prefix='overflow-children-') as temporary:
        window = Samples(build('overflow_children', temporary), display, temporary, (800, 400),
                         'Too many children')
        try:
            boxes = window.state()
            log = window.log.read_text()
            assert boxes['alive'] and boxes['d0'] and boxes['d60000'], boxes
            assert boxes['d69999'] is None, boxes
            note = 'the view has more than 65536 elements; the rest are left out'
            assert log.count(note) == 1, log
            assert window.process.poll() is None, log
            print('PASS 70000 elements: first ones shown, rest left out with one note')
        finally:
            window.close()


if __name__ == '__main__':
    display = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', display, '-screen', '0', '1024x900x24', '-nolisten', 'tcp'],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        many(display)
        overflow(display)
    finally:
        server.terminate()
        server.wait(10)
