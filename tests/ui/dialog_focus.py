"""A dialog gives its first field the focus, and one press of Enter answers once.

Without a field the dialog itself has the focus, so that Enter closes nothing. A held key
and a second press at once don't reach what is behind a dialog that closed.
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

    def do(step, command, *wanted):
        lines.clear()
        subprocess.run(['xdotool', *command.split()], check=True)
        time.sleep(1.5)
        assert lines == list(wanted), (step, lines)

    held = 'keydown Return sleep 1.5 keyup Return'
    subprocess.run(['xdotool', 'search', '--sync', '--onlyvisible', '--name', 'Dialog focus',
                    'windowfocus', '--sync'], check=True, stdout=subprocess.DEVNULL)
    time.sleep(2)
    do('a held key opens and does not send', f'key Tab {held}', 'open field')
    do('the field has the focus', 'key a key b', 'typed a', 'typed ab')
    do('two presses send once', 'key Return key Return', 'sent', 'open nothing')
    do('a later press opens again', 'key Return', 'open field')
    do('a held key sends once', held, 'sent', 'open nothing')
    do('a dialog without a field', 'key Tab key Return', 'open note')
    do('Enter does not close it', 'key Return')
    do('its button does', 'key Tab key Return', 'open nothing')
    assert app.poll() is None
    app.terminate()
    app.wait(20)
    print('PASS dialog focus: the first field or the dialog, and one answer to a press')


if '--inside' in sys.argv:
    inside()
    sys.exit()
binary = ROOT / 'build/dialog-focus'
if '--built' not in sys.argv:
    subprocess.run([ROOT / 'ziran', 'build', 'tests/ui/dialog_focus.tsx', '--target',
                    'native', '-o', binary], cwd=ROOT, check=True)
env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none')
subprocess.run([ROOT / 'tools/private-display', sys.executable, __file__, '--inside', binary],
               cwd=ROOT, env=env, check=True, timeout=120)
