"""A click beside a dialog closes it with closedby="any" only, and Escape unless "none".

dialog_closedby_browser.mjs holds the same steps against the browser's own dialogs.
"""
import os
from pathlib import Path
import subprocess
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[2]


def inside():
    app = subprocess.Popen(['stdbuf', '-oL', sys.argv[2]], cwd=ROOT, text=True,
                           stdout=subprocess.PIPE)
    lines = []
    threading.Thread(target=lambda: lines.extend(line.strip() for line in app.stdout),
                     daemon=True).start()
    window = subprocess.check_output(['xdotool', 'search', '--sync', '--onlyvisible',
                                      '--name', 'Closed by'], text=True).split()[-1]
    subprocess.run(['xdotool', 'windowfocus', '--sync', window], check=True)
    time.sleep(2)

    def do(step, command, *wanted):
        lines.clear()
        subprocess.run(['xdotool', *command.split()], check=True)
        time.sleep(0.7)
        assert lines == list(wanted), (step, lines)

    def at(x, y):
        return f'mousemove --window {window} {x} {y}'

    beside, middle = at(350, 560), at(200, 335)
    for index, (click, escape) in enumerate(
            [(True, True), (False, True), (False, False), (False, True), (False, True)]):
        show = f'{at(20, 20 + 40 * index)} click 1'
        do('opens', show, f'open d{index}')
        do('inside', f'{middle} click 1')
        do('from inside', f'{middle} mousedown 1 {beside} mouseup 1')
        do('to inside', f'{beside} mousedown 1 {middle} mouseup 1')
        do('beside', f'{beside} click 1', *['cancel', 'closed'][:2 * click])
        if click:
            do('opens again', show, f'open d{index}')
        do('Escape', 'key Escape', *['cancel', 'closed'][:2 * escape])
        if not escape:
            do('its button', f'{at(120, 275)} click 1', 'closed')
    assert app.poll() is None
    app.terminate()
    app.wait(20)
    print('PASS dialog closedby: any, closerequest, none, and the default')


if '--inside' in sys.argv:
    inside()
    sys.exit()
binary = ROOT / 'build/dialog-closedby'
if '--built' not in sys.argv:
    subprocess.run([ROOT / 'ziran', 'build', 'tests/ui/dialog_closedby.tsx', '--target',
                    'native', '-o', binary], cwd=ROOT, check=True)
env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none')
subprocess.run([ROOT / 'tools/private-display', sys.executable, __file__, '--inside', binary],
               cwd=ROOT, env=env, check=True, timeout=120)
