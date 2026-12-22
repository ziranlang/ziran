"""Check what happens to a word that is wider than its box, as in Chromium and on Android.

HTML and CSS text keeps the word whole, so flex rows and grids make room for it unless
overflow-wrap, word-break or a minimum width says otherwise. React Native's Text splits it.

Run: python3 tests/ui/long_words.py. It builds two native programs.
"""
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]


def boxes(source, last):
    """Build and run SOURCE on a private display and read its boxes until LAST appears."""
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none', ZIRAN_ROOT=str(ROOT))
    with tempfile.TemporaryDirectory(prefix='long-words-') as directory:
        program = Path(directory) / 'program'
        subprocess.run([ROOT / 'build/ziran-compile', 'build', ROOT / 'tests/ui' / source,
                        '--target', 'native', '-o', program], cwd=ROOT, env=env, check=True,
                       stdout=subprocess.DEVNULL)
        log = Path(directory) / 'log'
        with log.open('w') as output:
            window = subprocess.Popen([ROOT / 'tools/private-display', '-s', '-screen 0 640x900x24', 'stdbuf',
                                       '-oL', program], env=env, stdout=output,
                                      stderr=subprocess.STDOUT, start_new_session=True)
        try:
            end = time.monotonic() + 20
            while last not in log.read_text():
                assert window.poll() is None and time.monotonic() < end, log.read_text()
                time.sleep(0.05)
        finally:
            subprocess.run(['pkill', '-TERM', '-s', str(window.pid)])
            window.wait(10)
        found = re.findall(r'^box (\w+) (\S+) (\S+) (\S+) (\S+)$', log.read_text(), re.M)
    return {name: tuple(map(float, box)) for name, *box in found}


def same(got, want, what):
    assert abs(got - want) <= 2, f'{what}: {got}, expected {want}'


page = boxes('long_words.tsx', 'ready')
X, Y, WIDTH, HEIGHT = range(4)
word, day, title, line = (page[name][WIDTH] for name in ('word', 'day', 'title', 'line'))
row = page['line'][HEIGHT]
assert word > 70 and day > 60, 'the test font is missing'


def lines(name):
    return round(page[name][HEIGHT] / row)


assert lines('block') == 2, 'the long word stays whole and the next one goes below'
same(page['sticksOut'][WIDTH], word, 'an absolute box around the word')
same(page['rowWord'][WIDTH], word, 'a flex item')
same(page['rowNext'][X], word, 'the item after it')
for name in ('zeroWord', 'anywhereWord'):
    assert page[name][WIDTH] < word - 20, f'{name} may be narrower than the word'
assert lines('zeroWord') == 1 and lines('anywhereWord') == 3
same(page['breakWord'][WIDTH], word, 'break-word does not change the minimum width')
same(page['dayLong'][WIDTH], day, 'flex: 1 around the long day')
same(page['dayLeft'][WIDTH], (150 - day) / 2, 'the day before it')
same(page['dayRight'][WIDTH], (150 - day) / 2, 'the day after it')
same(page['titleBox'][WIDTH], title, 'a box around a title that cannot wrap')
assert page['titleZero'][WIDTH] < 120, 'min-width: 0 lets the title be cut'
same(page['centered'][X], (60 - word) / 2, 'a centered word sticks out on both sides')
same(page['gridWord'][WIDTH], word, 'a 1fr column')
same(page['gridZero'][WIDTH], 50, 'a 1fr column around min-width: 0')
same(page['wide'][WIDTH], 100 - line, 'an item shrinks below its width')
same(page['wideNext'][WIDTH], line, 'down to the minimum of the other')
same(page['limited'][WIDTH], 80, 'the item beside a minimum')
same(page['limitedNext'][WIDTH], 120, 'an item with a minimum')
assert lines('all') == 3 and lines('breaks') == 3 and lines('inherited') == 2
assert lines('hyphens') == 4, 'a line may end after a hyphen'
assert page['button'][WIDTH] > word, 'a button is as wide as its word'

native = boxes('long_words_react.tsx', 'box half')
assert native['word'][WIDTH] > 60
same(native['split'][WIDTH], 60, 'React Native text in a narrow view')
same(native['split'][HEIGHT], 2 * native['word'][HEIGHT], 'its two lines')
same(native['half'][WIDTH], 50, 'React Native text has no minimum width')
print('PASS long words stay whole in CSS text and split in React Native text')
