"""Check the popover paint order over a focused, nonempty native textarea."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def check(root, env):
    def run(*args):
        return subprocess.check_output(args, env=env, text=True, timeout=5).strip()

    with subprocess.Popen(['build/ziran-ui', sys.argv[1]], env=env) as app:
        try:
            window = subprocess.check_output(['xdotool', 'search', '--sync', '--name',
                '^Editor popover regression$'], env=env, text=True, timeout=12).splitlines()[0]
            run('xdotool', 'windowfocus', window)
            for w in ('360', '940'):
                run('xdotool', 'windowsize', '--sync', window, w, '360')
                run('xdotool', 'mousemove', '--window', window, '44', '44', 'click', '1')
                run('xdotool', 'type', 'draft')
                for visible in (True, False):
                    if not visible:
                        run('xdotool', 'key', 'Escape')
                    for _ in range(30):
                        time.sleep(.1)
                        assert app.poll() is None, "editor exited"
                        image = str(root / 'view.png')
                        run('import', '-window', window, image)
                        color = run('convert', image, '-format', '%[hex:p{200,95}]', 'info:')[:6]
                        if color.lower() == ('25d790' if visible else '232323'):
                            break
                    else:
                        raise AssertionError((w, visible, color))
            print('Focused editor popover ordering and dismissal passed at 360px and 940px')
        finally:
            app.terminate()


with tempfile.TemporaryDirectory() as folder:
    env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', ZX_NAMESPACE_ROOT=folder,
               XDG_CONFIG_HOME=folder, XDG_CACHE_HOME=folder, XDG_DATA_HOME=folder, XMODIFIERS='@im=none')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(key, None)
    with subprocess.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', '1024x600x24', '-nolisten', 'tcp'],
                          env=env, stdout=subprocess.PIPE) as display:
        try:
            env['DISPLAY'] = ':' + display.stdout.readline().decode().strip()
            check(Path(folder), env)
        finally:
            display.terminate()
