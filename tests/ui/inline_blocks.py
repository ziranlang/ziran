"""A block becomes a part of its line under the mouse, and a link gets a block and loses it.

Run: python3 tests/ui/inline_blocks.py. Set ZIRAN_RUN to use another runner.
"""
import os
from pathlib import Path
import subprocess
import tempfile
import time

from box_shadows import RUNNER, private_display
from snackbar import BUILD, ROOT

SIZE = WIDTH, HEIGHT = 300, 200
PART, TOP = (255, 204, 136), 94  # the color of the block, and where the line with the link begins


def picture(window, env):
    return subprocess.run(['import', '-window', window, '-depth', '8', 'rgb:-'], env=env, check=True,
                          capture_output=True).stdout


def pixel(raw, x, y):
    return tuple(raw[3 * (y * WIDTH + x):][:3])


def part(raw):
    """How wide the block is."""
    return max(sum(pixel(raw, x, y) == PART for x in range(WIDTH)) for y in range(0, 60, 2))


def lines(raw):
    """How many lines of text stand below the button."""
    inked = [any(sum(pixel(raw, x, y)) < 500 for x in range(WIDTH)) for y in range(TOP, HEIGHT)]
    rows = [y for y, ink in enumerate(inked) if ink]
    return len({(y - rows[0]) // 25 for y in rows})


def main():
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    with tempfile.TemporaryDirectory(prefix='inline-blocks-') as folder, private_display() as env['DISPLAY']:
        image = Path(folder) / 'blocks.zx'
        subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / 'tests/ui/inline_blocks.tsx', '-o', image],
                       cwd=ROOT, env=env, capture_output=True, check=True)
        app = subprocess.Popen(['timeout', '60', RUNNER, image], env=env)

        def tool(*words):
            return subprocess.run(['xdotool', *map(str, words)], env=env, capture_output=True, text=True).stdout

        def until(wanted, *words):
            """Do WORDS, and wait for WANTED: the block's width and the lines."""
            if words:
                tool(*words)
            found = None
            for _ in range(50):
                time.sleep(.1)
                raw = picture(window, env)
                found = 'all' if part(raw) == WIDTH else 'some' if part(raw) else 'none', lines(raw)
                if found == wanted:
                    return raw
            raise AssertionError(f'{words}: {found} instead of {wanted}')

        try:
            for _ in range(100):
                window = tool('search', '--onlyvisible', '--name', '^Inline blocks$').split()
                if window:
                    break
                time.sleep(.1)
            window = window[-1]
            tool('windowmove', window, 0, 0, 'windowsize', window, *SIZE)
            away, button = ('mousemove', 280, 190), ('mousemove', 30, 73, 'click', 1)
            first = until(('all', 1), *away)
            until(('some', 1), 'mousemove', 150, 40)
            until(('all', 4), *button, *away)
            assert until(('all', 1), *button, *away) == first, 'the window is not as at the start'
        finally:
            app.terminate()
            app.wait(10)
    print('PASS a block and a line change into each other')


if __name__ == '__main__':
    main()
