#!/usr/bin/env python3
"""Run with python3 tests/zx-image/page_visibility.py [path/to/runner]."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]


def check(runner, image):
    from Xlib import X, Xatom, display
    db = display.Display()
    log = image.with_suffix('.log')
    with log.open('w') as out:
        app = subprocess.Popen(['stdbuf', '-oL', runner, image], stdout=out,
                               env=dict(os.environ, XDG_DATA_HOME=str(image.parent)))
    expected = ['initial false visible']

    def wait():
        deadline = time.monotonic() + 10
        while True:
            lines = log.read_text().splitlines()
            assert app.poll() is None and lines == expected[:len(lines)], (lines, expected)
            for win in db.screen().root.query_tree().children:
                if (win.get_wm_name() == "Page visibility" and lines == expected
                        and (len(lines) > 1 or win.get_attributes().map_state == X.IsViewable)):
                    return win
            assert time.monotonic() < deadline, (lines, expected)
            time.sleep(.05)

    try:
        window = wait()
        # Focus is an accessibility event. Neither change should hide the page.
        window.set_input_focus(X.RevertToParent, X.CurrentTime)
        assert db.get_input_focus().focus == window
        root = db.screen().root
        root.set_input_focus(X.RevertToParent, X.CurrentTime)
        assert db.get_input_focus().focus == root
        state = db.intern_atom('_NET_WM_STATE')
        hidden = db.intern_atom('_NET_WM_STATE_HIDDEN')
        for action, flag, name in [
            (window.unmap, 'true', 'hidden'), (window.map, 'false', 'visible'),
            (lambda: window.change_property(state, Xatom.ATOM, 32, [hidden]), 'true', 'hidden'),
            (lambda: window.delete_property(state), 'false', 'visible'),
        ]:
            action()
            db.sync()
            expected.extend([f'visibilitychange {flag} {name} true true false true',
                             'handler ' + name, 'window ' + flag, 'frame ' + name])
            wait()

        for width, height, matches, changed in [
            (300, 130, 'true', True), (320, 130, 'true', False),
            (320, 160, 'true', False), (299, 160, 'false', True),
        ]:
            window.configure(width=width, height=height)
            db.sync()
            expected.append(f'resize {width} {height} {matches} true true')
            if changed:
                expected.append(f'change {matches} (min-width: 300px) true true')
            expected.append('animation ' + matches)
            wait()
    finally:
        app.kill()
        app.wait()
        db.close()
    print('PASS document visibility on focus changes, unmap, remap, minimize and restore')
    print('PASS native resize, matchMedia changes and animation frame ordering')


if __name__ == '__main__':
    if sys.argv[1:2] == ['--private']:
        check(sys.argv[2], Path(sys.argv[3]))
    else:
        runners = ([Path(sys.argv[1]).resolve()] if len(sys.argv) > 1 else
                   [ROOT / 'build/ziran-ui', ROOT / 'build/ziran-run'])
        env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0')
        for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
            env.pop(key, None)
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / 'page_visibility.zx'
            subprocess.run([ROOT / 'build/ziran-compile', 'build', Path(__file__).with_suffix('.tsx').resolve(),
                            '--target', 'zx', '-o', image], check=True, cwd=ROOT, env=env)
            for runner in runners:
                print(f'Checking {runner.name}', flush=True)
                subprocess.run([ROOT / 'tools/private-display', sys.executable, __file__,
                                '--private', runner, image], check=True, env=env)
