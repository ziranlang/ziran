"""Check list boxes (`select` with multiple or size), with Chromium as the reference.

The test compares every place and size of tests/ui/list_box.tsx with Chromium's. Then it
clicks, taps, types and scrolls on a private display and follows what the program is told.

Run: python3 tests/ui/list_box.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time

from snackbar import BUILD, ROOT, RUNNER

SOURCE = ROOT / 'tests/ui/list_box.tsx'
SCRIPT = '''<script>
const root = document.getElementById("b0").getBoundingClientRect();
document.title = [...document.querySelectorAll("[id^=b]")].map((node) => {
  const box = node.getBoundingClientRect();
  return ["box", node.id, box.x - root.x, box.y - root.y, box.width, box.height].join(" ");
}).join("\\n");
</script>'''
env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none', ZIRAN_ROOT=str(ROOT))


def boxes(text):
    found = re.findall(r'box (b\d+) (\S+) (\S+) (\S+) ([\d.]+)', text)
    return {name: tuple(map(float, box)) for name, *box in found}


def chromium(directory):
    markup = re.search(r'<main.*</main>', SOURCE.read_text(), re.S)[0]
    page = Path(directory) / 'list.html'
    page.write_text('<!doctype html><body>' + re.sub(r'=\{(\d+)\}', r'="\1"', markup) + SCRIPT)
    done = subprocess.run(
        ['chromium', '--headless', '--no-sandbox', f'--user-data-dir={directory}/profile',
         '--dump-dom', page.as_uri()], env=env, capture_output=True, text=True, timeout=60)
    return boxes(done.stdout)


class List:
    def __init__(self, image, directory):
        self.log = Path(directory) / 'log'
        self.process = subprocess.Popen(['stdbuf', '-oL', RUNNER, image], env=env, text=True,
                                        stdout=self.log.open('w'), stderr=subprocess.STDOUT)
        self.until(lambda: 'picked' in self.log.read_text())
        self.id = self.tool('search', '--onlyvisible', '--name', 'List boxes').split()[-1]
        self.tool('windowmove', self.id, '0', '0')
        time.sleep(0.5)

    def tool(self, *arguments):
        return subprocess.run(['xdotool', *map(str, arguments)], env=env, capture_output=True,
                              text=True, check=True).stdout

    def until(self, ready, seconds=5):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            assert self.process.poll() is None, self.log.read_text()[-2000:]
            value = ready()
            if value:
                return value
            time.sleep(0.03)
        return None

    def picked(self):
        return re.findall(r'^picked (.*)$', self.log.read_text(), re.M)[-1]

    def expect(self, text):
        assert self.until(lambda: self.picked() == text), (text, self.picked())

    def same(self):
        """What was picked last after something that changes nothing."""
        time.sleep(0.4)
        return self.picked()

    def click(self, x, row, key=None, button=1, top=0):
        self.tool('mousemove', '--window', self.id, x, top + 10 + 19 * row)
        if key:
            self.tool('keydown', key, 'click', button, 'keyup', key)
        else:
            self.tool('click', button)

    def keys(self, *names):
        self.tool('key', *names)

    def shot(self, path):
        subprocess.run(['import', '-window', self.id, path], env=env, check=True)


def drive(window, top, shots):
    many, one, held, late = 30, 170, 310, 450

    def click(x, row, key=None):
        window.click(x, row, key, top=top)

    click(late, 4)
    assert window.same() == '', 'the choice is in view and stays the same'
    click(late, 3)
    window.expect('late=row 14')
    click(many, 0)
    window.expect('many=row 0')
    click(many, 3, 'ctrl')
    window.expect('many=row 0+row 3')
    click(many, 0, 'ctrl')
    window.expect('many=row 3')
    click(many, 2)
    assert window.same() == 'many=row 3', 'a disabled option'
    click(many, 1)
    window.expect('many=row 1')
    click(many, 4, 'shift')
    window.expect('many=row 1+row 3+row 4')
    window.keys('Down')
    window.expect('many=row 5')
    window.keys('shift+Down')
    window.expect('many=row 5+row 6')
    window.keys('ctrl+Down', 'ctrl+Down')
    assert window.same() == 'many=row 5+row 6', 'Ctrl only moves'
    if shots:
        window.shot(Path(shots) / 'list-keys.png')
    window.keys('ctrl+space')
    window.expect('many=row 5+row 6+row 8')
    window.keys('End')
    window.expect('many=row 19')
    click(many, 4)
    assert window.same() == 'many=row 19', 'the last row is in view'
    click(many, 3)
    window.expect('many=row 18')
    for _ in range(12):
        window.click(many, 1, button=4, top=top)
    time.sleep(0.4)
    click(many, 1)
    window.expect('many=row 1')
    window.keys('ctrl+a')
    window.expect('many=' + '+'.join(f'row {i}' for i in range(20) if i != 2))

    click(one, 2)
    window.expect('one=row 2')
    click(one, 4, 'ctrl')
    window.expect('one=row 4')
    window.keys('Page_Down')
    window.expect('one=row 8')
    window.tool('type', 'row 13')
    window.expect('one=row 13')
    window.keys('Home')
    window.expect('one=row 0')

    click(held, 0, 'ctrl')
    window.expect('held=a+b')
    click(held, 2, 'ctrl')
    assert window.same() == 'held=a+b', 'the program refuses c'
    click(held, 1, 'ctrl')
    window.expect('held=a')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep screenshots in this directory')
    shots = parser.parse_args().shots
    env['DISPLAY'] = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', env['DISPLAY'], '-screen', '0', '640x660x24', '-nolisten',
                               'tcp'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        with tempfile.TemporaryDirectory(prefix='list-') as directory:
            image = Path(directory) / 'list.zx'
            subprocess.run([BUILD / 'ziran-compile', 'build', SOURCE, '-o', image], cwd=ROOT,
                           env=env, check=True)
            expected = chromium(directory)
            window = List(image, directory)
            try:
                actual = boxes(window.log.read_text())
                if shots:
                    window.shot(Path(shots) / 'list.png')
                assert len(expected) == 27, expected
                wrong = [f'{name}: {actual.get(name)}, Chromium {box}'
                         for name, box in expected.items()
                         if name not in actual
                         or any(abs(a - b) > 1 for a, b in zip(actual[name], box))]
                assert not wrong, 'boxes differ\n' + '\n'.join(wrong)
                print('PASS 27 boxes match Chromium')
                drive(window, int(actual['b0'][3]), shots)
                print('PASS clicks, keys and wheel choose the right options')
            finally:
                window.process.terminate()
                window.process.wait(10)
    finally:
        server.terminate()
        server.wait(10)


if __name__ == '__main__':
    main()
