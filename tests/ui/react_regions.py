"""The focus stays with its field, rows around it stay, and headers stick and push.

Two React Native programs: fields with a new one above them, and a list, a section list
and a scroll view with sticky headers. A column of each picture shows the headers.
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


def column():
    data = subprocess.check_output(['import', '-window', 'root', '-crop', '1x600+100+0',
                                    '-depth', '8', 'rgb:-'])
    pixels = [data[i:i + 3].hex() for i in range(0, len(data), 3)]
    return [(len(list(same)), color) for color, same in itertools.groupby(pixels)]


def run(name, last, on_line):
    app = subprocess.Popen(
        ['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
         f'modules/react/tests/{name}.tsx'], cwd=ROOT, text=True, stdout=subprocess.PIPE)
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


def inside():
    typed = {'draw 1': 'x', 'draw 4': 'y'}

    def field(line):
        if line in typed:
            keys(typed.pop(line))

    lines = run('focus-place', 'draw 5', field)
    told = [line for line in lines if not line.startswith('draw')]
    assert told == ['focus a', 'a ax', 'a axy'], lines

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
    print('PASS focus stays with its field and its rows; headers stick and push')


if '--inside' in sys.argv:
    inside()
else:
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY',
                          'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x600x24',
                    sys.executable, __file__, '--inside'], env=env, check=True, timeout=300)
