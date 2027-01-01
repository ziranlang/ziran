"""React Native's onTextLayout, adjustsFontSizeToFit, onContentSizeChange and onScroll of a
field, stickyHeaderHiddenOnScroll, hasTVPreferredFocus and selectionColor.

The program measures itself. The test selects a text in it and looks for the color."""
import json
import os
from pathlib import Path
import subprocess as sp
import sys
import tempfile
from time import monotonic, sleep

ROOT = Path(__file__).resolve().parents[2]
PIXELS = 320 * 700


def picture():
    data = sp.check_output(['import', '-window', 'root', '-depth', '8', 'rgb:-'])
    return [data[at:at + 3] for at in range(0, len(data), 3)]


def inside(image):
    with tempfile.TemporaryDirectory() as directory:
        log = Path(directory) / 'log'
        with log.open('w') as stream:
            app = sp.Popen([ROOT / 'build/ziran-compile', 'run', image], stdout=stream)
        try:
            end = monotonic() + 90
            while 'done' not in log.read_text() and monotonic() < end and app.poll() is None:
                sleep(0.1)
            said = log.read_text().splitlines()
            assert 'done' in said, (app.poll(), said)
            assert 'preferred' in said and 'first' not in said, said
            found = json.loads(next(line for line in said if line.startswith('{')))
            check(found)
            green = bytes((0, 255, 0))
            assert green not in picture(), 'the selection shows too early'
            sp.run(['xdotool', 'mousemove', '30', '15', 'click', '--repeat', '2', '1'],
                   check=True)
            sleep(1)
            assert picture().count(green) > 200, 'the selected text has not its color'
        finally:
            app.terminate()
            app.wait(timeout=5)


def check(found):
    lines = found['lines']
    plain = lines['plain']
    assert len(plain) > 2, plain
    assert ''.join(line['text'] for line in plain).startswith('one two three four'), plain
    assert set(plain[0]) == {'text', 'x', 'y', 'width', 'height', 'descender', 'capHeight',
                             'ascender', 'xHeight'}, plain[0]
    for before, line in zip(plain, plain[1:]):
        assert line['y'] == before['y'] + before['height'], plain
    assert all(0 < line['width'] <= 120 for line in plain), plain
    # A text that shrinks takes one line. At its smallest size it is cut.
    fitted, limited, boxed = lines['fitted'], lines['limited'], lines['boxed']
    assert len(fitted) == 1 and fitted[0]['width'] <= 120, fitted
    assert fitted[0]['capHeight'] < plain[0]['capHeight'], (fitted, plain)
    assert len(limited) == 1 and limited[0]['text'].rstrip('\ufeff').endswith('…'), limited
    assert abs(limited[0]['capHeight'] - 16 * 0.711) < 0.01, limited
    assert sum(line['height'] for line in boxed) <= 40, boxed
    sizes = [tuple(map(float, size.split())) for size in found['sizes']]
    assert len(sizes) == 2 and sizes[0][0] == 200 and sizes[1][1] > 4 * sizes[0][1], sizes
    assert found['scrolled'] and found['scrolled'][-1] > 0, found
    # The header hides as far as the contents move, and comes back as far as they return.
    start, hidden, back, again = found['tops']
    assert (hidden - start, back - start, again - start) == (-20, -8, 10), found['tops']


if len(sys.argv) > 1:
    inside(sys.argv[1])
    sys.exit()
env = {key: value for key, value in os.environ.items() if key not in (
    'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
with tempfile.TemporaryDirectory(prefix='ziran-react-measures-') as directory:
    image = Path(directory) / 'measures.zx'
    sp.run([ROOT / 'build/ziran-compile', 'build', 'modules/react/tests/text-measures.tsx',
            '-o', image], cwd=ROOT, env=env, check=True)
    sp.run([ROOT / 'tools/private-display', '-s', '-screen 0 320x700x24', sys.executable,
            __file__, image], cwd=ROOT, env=env, check=True, timeout=240)
print('PASS text lines, shrinking texts, field contents, hiding header, preferred focus')
