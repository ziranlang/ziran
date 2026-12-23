"""Check colors that let the page show through, with Chromium as the reference.

Text, borders, outlines, shadows, lines under text, pictures and selected text take
these colors, directly or as currentcolor. The test draws the same cells in a Ziran window on a
private display and in headless Chromium, and compares the middle of every cell.
Run: python3 tests/ui/text_alpha.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

from snackbar import BUILD, ROOT

CELL, COLUMNS, SIZE = 40, 10, (400, 320)
COLORS = ('rgba(0, 0, 0, 0.87)', 'rgb(0 0 0 / 60%)', 'hsla(210, 60%, 40%, 0.5)',
          'hsl(210 60% 40% / 50%)', '#1976d280', '#0008', 'transparent',
          'color-mix(in srgb, #1976d2 40%, transparent)', 'rgba(255, 255, 255, 0.7)', '#d32f2f')
FULL = '█'
GLASS = 'color: rgba(25, 118, 210, 0.5)'
CELLS = (
    # Style of the cell, its content
    *((f'color: {color}', FULL) for color in COLORS),
    *((f'border: 20px solid {color}', '') for color in COLORS),
    *((f'outline: 20px solid {color}; outline-offset: -20px', '') for color in COLORS),
    (GLASS, f'<span>{FULL}</span>'),
    (GLASS, f'<span style="color: inherit">{FULL}</span>'),
    (GLASS, f'<span style="color: rgba(0, 0, 0, 0.5)">{FULL}</span>'),
    (f'{GLASS}; opacity: 0.5', FULL),
    (f'{GLASS}; border: 20px solid', ''),
    (f'{GLASS}; border: 20px solid currentcolor', ''),
    (f'{GLASS}; background: currentcolor', ''),
    (f'{GLASS}; background: color-mix(in srgb, currentcolor 50%, #fff)', ''),
    (f'{GLASS}; background: linear-gradient(currentcolor, currentcolor)', ''),
    (GLASS, '<div style="border: 20px solid; border-color: inherit"></div>'),
    (f'{GLASS}; outline: 20px solid currentcolor; outline-offset: -20px', ''),
    (GLASS, '<div style="width: 10px; height: 10px; box-shadow: 0 0 0 30px currentcolor"></div>'),
    (GLASS, '<div style="height: 10px; box-shadow: 0 15px"></div>'),
    (GLASS, '<svg width="40" height="40" viewBox="0 0 40 40">'
            '<path fill="currentColor" d="M0 0H40V40H0Z"></path></svg>'),
    (GLASS, '<svg width="40" height="40" viewBox="0 0 40 40"><path fill="none"'
            ' stroke="currentColor" stroke-width="30" d="M0 20H40"></path></svg>'),
    ('color: transparent; border: 20px solid #d32f2f80', ''),
    ('background: #fff; color: rgba(0, 0, 0, 0.38)', FULL),
    ('background: #121212; color: rgba(255, 255, 255, 0.7)', FULL),
    ('animation: fade 2s linear -1s paused', FULL),
    ('', f'<input placeholder="{FULL}"></input>'),
    ('', f'<input value="{FULL}"></input>'),
    ('', f'<input id="chosen" value="{FULL}"></input>'),
)
# The strongest color in the middle column belongs to the line.
BLANK = '\u00a0\u00a0'
LINES = (
    (f'{GLASS}; font-size: 24px; text-decoration: underline', BLANK),
    ('font-size: 24px; text-decoration: underline rgba(211, 47, 47, 0.5)', BLANK),
    (f'{GLASS}; font-size: 24px; text-decoration: line-through', BLANK),
)
SHEET = '''body { margin: 0 }
.page { position: relative; width: 400px; height: 320px; background: #ffe0b0; overflow: hidden }
.cell { position: absolute; width: 40px; height: 40px; box-sizing: border-box; overflow: hidden;
  font: 40px/40px monospace; white-space: pre }
input { appearance: none; box-sizing: border-box; width: 40px; height: 40px; margin: 0; padding: 0;
  border: 0; outline: none; background: transparent; color: rgba(25, 118, 210, 0.5); font: inherit }
input::placeholder { color: rgba(0, 0, 0, 0.38); opacity: 1 }
input::selection { background: rgba(25, 118, 210, 0.3); color: rgba(255, 255, 255, 0.6) }
@keyframes fade { from { color: rgba(0, 0, 0, 1) } to { color: rgba(0, 0, 0, 0) } }
'''


def markup():
    cells = ''.join(
        f'<div class="cell" style="left: {i % COLUMNS * CELL}px; top: {i // COLUMNS * CELL}px;'
        f' {style}">{content}</div>' for i, (style, content) in enumerate(CELLS + LINES))
    return f'<div class="page">{cells}</div>'


def pixels(picture):
    raw = subprocess.run(['convert', picture, '-crop', f'{SIZE[0]}x{SIZE[1]}+0+0', '-depth', '8',
                          'rgb:-'], capture_output=True, check=True).stdout
    assert len(raw) == SIZE[0] * SIZE[1] * 3, 'the picture is too small'
    return lambda x, y: tuple(raw[(y * SIZE[0] + x) * 3:(y * SIZE[0] + x) * 3 + 3])


def colors(picture):
    at = pixels(picture)
    found = []
    for i in range(len(CELLS) + len(LINES)):
        x, y = i % COLUMNS * CELL + 12, i // COLUMNS * CELL
        column = [at(x, y + line) for line in range(CELL)]
        found.append(column[20] if i < len(CELLS) else
                     max(column, key=lambda c: sum(abs(a - b) for a, b in zip(c, column[0]))))
    return found


def chromium(directory):
    page = Path(directory) / 'page.html'
    page.write_text(f'<!doctype html><meta charset="utf-8"><style>{SHEET}</style>{markup()}'
                    '<script>chosen.focus(); chosen.select()</script>')
    picture = Path(directory) / 'chromium.png'
    subprocess.run(['chromium', '--headless', '--no-sandbox', '--hide-scrollbars',
                    f'--user-data-dir={directory}/profile', f'--screenshot={picture}',
                    f'--window-size={SIZE[0]},{SIZE[1] + 200}', page.as_uri()],
                   capture_output=True, check=True, timeout=60)
    return picture


def ziran(directory):
    (Path(directory) / 'page.css').write_text(SHEET)
    source = Path(directory) / 'page.tsx'
    body = markup().replace('class="', 'className="')
    source.write_text(f'import "./page.css";\nexport default () => (<window title="Alpha"'
                      f' w={{{SIZE[0]}}} h={{{SIZE[1]}}}>{body}</window>);\n')
    image, picture = Path(directory) / 'page.zx', Path(directory) / 'ziran.png'
    hidden = 'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'
    env = {key: value for key, value in os.environ.items() if key not in hidden}
    env.update(ZIRAN_ROOT=str(ROOT), HARMONY_DESKTOP_RECOVERY='0')
    subprocess.run([BUILD / 'ziran-compile', 'build', source, '-o', image], env=env, check=True)
    env['DISPLAY'] = display = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', display, '-screen', '0', '640x480x24', '-nolisten', 'tcp'],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    window = None
    try:
        time.sleep(1)
        window = subprocess.Popen([os.environ.get('ZIRAN_RUN', BUILD / 'ziran-ui'), image], env=env)
        found = subprocess.run(['xdotool', 'search', '--sync', '--onlyvisible', '--name', 'Alpha'],
                               env=env, capture_output=True, text=True, check=True, timeout=30)
        time.sleep(1)
        i = next(i for i, (_, content) in enumerate(CELLS) if 'chosen' in content)
        subprocess.run(['xdotool', 'mousemove', '--window', found.stdout.split()[-1],
                        str(i % COLUMNS * CELL + 12), str(i // COLUMNS * CELL + 20), 'click', '1',
                        'sleep', '0.3', 'key', 'ctrl+a', 'sleep', '0.5'], env=env, check=True)
        subprocess.run(['import', '-window', found.stdout.split()[-1], picture], env=env, check=True)
    finally:
        for process in (window, server):
            if process:
                process.terminate()
                process.wait(10)
    return picture


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep both pictures in this directory')
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='alpha-') as directory:
        pictures = chromium(directory), ziran(directory)
        if options.shots:
            for picture in pictures:
                (Path(options.shots) / picture.name).write_bytes(picture.read_bytes())
        expected, actual = map(colors, pictures)
    wrong = [f'{style} {content}: {b}, Chromium {a}'
             for (style, content), a, b in zip(CELLS + LINES, expected, actual)
             if any(abs(p - q) > 2 for p, q in zip(a, b))]
    assert not wrong, 'colors differ\n' + '\n'.join(wrong)
    print(f'PASS {len(expected)} colors match Chromium')
