"""The focus stays with its field, rows around it stay, and headers stick and push.

React Native programs: fields with a new one above them, Pressables, a list, a section
list and a scroll view with sticky headers, inverted lists and lists in lists, and a page
without React. A column of each picture shows the headers and rows.
"""
import itertools
import os
from pathlib import Path
import subprocess
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
WHITE, RED, GREEN, BLUE, YELLOW = 'ffffff', 'ff0000', '00ff00', '0000ff', 'ffff00'
# A header 40 high at the top; the next one 15 below the top pushes the first.
PICTURES = {
    'sections': [(40, RED), (560, WHITE)],
    'item 5': [(40, RED), (560, WHITE)],
    'section 1': [(15, RED), (40, GREEN), (545, WHITE)],
    'section 1, item 10': [(40, GREEN), (550, WHITE), (10, BLUE)],
    'scroll': [(100, YELLOW), (40, RED), (460, WHITE)],
    'scroll 300': [(40, RED), (300, WHITE), (40, GREEN), (220, WHITE)],
    'scroll 625': [(15, RED), (40, GREEN), (545, WHITE)],
}
BLACK = '000000'


def row(color):
    """A row of the inverted list with the separator above it."""
    return [(10, WHITE), (30, BLACK), (70, color)]


# The newest row stands at the bottom, upright. A header of a mirrored list sticks at the
# top and lets go one header before the next one, as in React Native.
INVERTED = {
    'wheel': [*row(GREEN), *row(RED), *row(BLUE), *row(GREEN), *row(RED), (50, YELLOW)],
    'empty': [(500, WHITE), (30, BLACK), (70, RED)],
    'sections': [(560, WHITE), (40, RED)],
    'before section 1': [(600, WHITE)],
    'in section 1': [(40, GREEN), (560, WHITE)],
    'before section 2': [(40, GREEN), (560, WHITE)],
    'letting go': [(30, WHITE), (40, GREEN), (530, WHITE)],
    'section 2 comes': [(20, BLUE), (40, WHITE), (40, GREEN), (500, WHITE)],
}


def column(x=100):
    data = subprocess.check_output(['import', '-window', 'root', '-crop', f'1x600+{x}+0',
                                    '-depth', '8', 'rgb:-'])
    pixels = [data[i:i + 3].hex() for i in range(0, len(data), 3)]
    return [(len(list(same)), color) for color, same in itertools.groupby(pixels)]


def run(name, last, on_line):
    app = subprocess.Popen(
        ['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
         name if '/' in name else f'modules/react/tests/{name}.tsx'], cwd=ROOT, text=True, stdout=subprocess.PIPE)
    clock = threading.Timer(120, app.kill)
    clock.start()
    lines = []
    for line in app.stdout:
        lines.append(line.strip())
        on_line(line.strip())
        if line.startswith(last):
            break
    clock.cancel()
    app.terminate()
    app.wait(20)
    return lines


def keys(text):
    time.sleep(.2)
    subprocess.run(['xdotool', 'type', text], check=True)


def tool(*words):
    subprocess.run(['xdotool', *map(str, words)], check=True)


def told(name, typed):
    """Types at the given lines, and returns what the fields said."""
    def field(line):
        if line in typed:
            typed.pop(line)()

    return [line for line in run(name, 'draw 5', field) if not line.startswith('draw')]


def fields():
    def select():
        keys('x')
        tool('key', 'shift+Home')

    # What is selected stays selected, so the next letter replaces it.
    lines = told('focus-place', {'draw 1': select, 'draw 4': lambda: keys('y')})
    assert lines == ['focus a', 'a ax', 'a y'], lines
    lines = told('tests/ui/focus_place.tsx',
                 {'draw 1': lambda: keys('x'), 'draw 4': lambda: keys('y')})
    assert lines == ['own ownx', 'own ownxy'], lines


def presses():
    seen = []

    def press(line):
        if line == 'ready':
            seen.append(column(200))
            tool('mousemove', 200, 110, 'click', 3)
        elif line == 'held b':
            tool('click', 1)
        elif line == 'pressed b':
            time.sleep(.3)
            seen.append(column(200))
            tool('key', 'Tab')
            time.sleep(.3)
            seen.append(column(200))
            tool('key', 'Return')

    lines = run('focus-press', 'pressed c', press)
    assert lines == ['ready', 'held b', 'pressed b', 'pressed c'], lines
    assert seen[0] == seen[1] != seen[2], seen


def inverted():
    def picture(line):
        if line in INVERTED:
            seen = column(200)
            assert seen == INVERTED[line], (line, seen)
        if line == 'wheel':
            tool('mousemove', 200, 300, 'click', 4, 'click', 4, 'click', 4)
        if line.startswith('at '):
            offsets.append(int(line.split()[1]))
        if line == 'moved':
            # Up is towards the older rows. The heading of row 1, 210 above the bottom.
            assert offsets and offsets[-1] > 0, offsets
            tool('mousemove', 15, 600 - 260 + offsets[-1], 'click', 1)

    offsets = []
    lines = run('inverted', 'done', picture)
    assert 'pressed 1' in lines and not set(INVERTED) - set(lines), lines


def nested():
    lines = run('nested-lists', 'inner command', lambda line: None)
    counts = [line.split() for line in lines]
    # 42 rows of 50 after a heading of 100 reach one viewport past an offset of 1,000.
    assert counts[0][:2] == ['start', '24'] and counts[1][:2] == ['down', '42'], lines
    assert lines[2].startswith('No scrollTo method provided.'), lines


def regions():
    def picture(line):
        if line.startswith('far away'):
            rows = [int(row) for row in line.split()[2].split(',')]
            assert set(range(16)) <= set(rows) and 180 in rows and 100 not in rows, line
            keys('z')
        wanted = PICTURES.get(line)
        if wanted:
            seen = column()
            assert seen == wanted, (line, seen)

    lines = run('regions', 'done', picture)
    assert 'typed threez' in lines and 'blur' not in lines and lines[-1] == 'done', lines
    assert not set(PICTURES) - set(lines), lines


def inside():
    presses()
    if '--presses' in sys.argv:
        print('PASS secondary click, primary click and keyboard press')
        return
    fields()
    regions()
    inverted()
    nested()
    print('PASS focus stays with its field and its rows; headers stick and push; '
          'inverted and nested lists')


if '--inside' in sys.argv:
    inside()
else:
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY',
                          'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x600x24',
                    sys.executable, __file__, '--inside', *sys.argv[1:]], env=env, check=True, timeout=300)
