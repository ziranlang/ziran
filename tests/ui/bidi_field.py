"""The caret walks through mixed text in a field from cell to cell as in Chromium.

First: make build/ziran-ui
Then: tools/private-app python3 tests/ui/bidi_field.py
"""
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
CELL, WIDTH, HEIGHT = 12, 480, 40
env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))


def tool(*words):
    return subprocess.run(words, env=env, check=True, capture_output=True).stdout


recorded = {tuple(line.split('|')[:2]): list(map(int, line.split('|')[2].split()))
            for line in (ROOT / 'tests/ui/bidi_carets.txt').read_text().splitlines()
            if not line.startswith('#')}
fields = re.findall(r'\["(ltr|rtl|auto)", "(.*)"\]', (ROOT / 'tests/ui/bidi_field.tsx').read_text())

with tempfile.TemporaryDirectory(prefix='ziran-bidi-') as folder:
    picture = Path(folder) / 'window.png'
    app = subprocess.Popen([ROOT / 'build/ziran-compile', 'run', 'tests/ui/bidi_field.tsx'],
                           cwd=ROOT, env=env)
    try:
        window = tool('xdotool', 'search', '--sync', '--onlyvisible', '--name',
                      '^Bidi field$').split()[0].decode()
        tool('xdotool', 'windowsize', '--sync', window, str(WIDTH), str(HEIGHT * len(fields)))

        def caret(field):
            """The only thing in the top row of a line of text is the caret."""
            tool('import', '-window', window, picture)
            raw = tool('convert', picture, '-crop', f'{WIDTH}x1+0+{HEIGHT * field + 9}',
                       '-depth', '8', 'rgb:-')
            red = [x for x in range(WIDTH) if raw[3 * x] > 200 and raw[3 * x + 1] < 100]
            return red[0] if len(red) == 1 else None

        def stands(field, wanted, what):
            deadline = time.monotonic() + 5
            while (found := caret(field)) != wanted:
                assert time.monotonic() < deadline, (fields[field], what, found, wanted)
                time.sleep(.05)

        for number, (direction, text) in enumerate(fields):
            cells = recorded[direction, text]
            rtl = cells[0] != 0
            left = WIDTH - len(text) * CELL if rtl else 0
            # In a text from right to left the caret stands before the edge, not behind it.
            places = [left + cell * CELL - rtl for cell in cells]
            tool('xdotool', 'mousemove', '--window', window, '200', str(HEIGHT * number + 20),
                 'click', '1', 'key', 'Home')
            stands(number, places[0], 'Home')
            for at, place in enumerate(places[1:], 1):
                tool('xdotool', 'key', 'Left' if rtl else 'Right')
                stands(number, place, f'step {at}')
            for at in range(len(places) - 2, -1, -1):
                tool('xdotool', 'key', 'Right' if rtl else 'Left')
                stands(number, places[at], f'back to {at}')
            tool('xdotool', 'key', 'End')
            stands(number, places[-1], 'End')
    finally:
        app.terminate()
        app.wait(10)
print(f'PASS the caret walks through {len(fields)} mixed texts as in Chromium')
