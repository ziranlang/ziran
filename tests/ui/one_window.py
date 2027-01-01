#!/usr/bin/env python3
"""A new start of an app shows or replaces its window instead of opening another.

Run: python3 tests/ui/one_window.py
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'tests/ui/one_window/main.tsx'
HIDDEN = ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')


class App:
    """One app in a folder of its own, with what its builds have in common."""

    def __init__(self, folder, name, saves=True, several=False, refuses=False):
        self.project, self.name, self.build = folder / name, name, 0
        self.values = {'SAVES': saves, 'SEVERAL': several, 'REFUSES': refuses}
        self.running = []
        (self.project / 'assets').mkdir(parents=True)
        subprocess.run(['convert', '-size', '64x64', 'xc:#ff0000',
                        self.project / 'assets/icon.png'], check=True)
        (self.project / 'ziran.toml').write_text(
            f'[app]\nid = "{name}"\nsource = "main.tsx"\n[dependencies]\n')
        self.newer()
        subprocess.run([ROOT / 'build/ziran-compile', 'update'], cwd=self.project, check=True)

    def newer(self, broken=False):
        self.build += 1
        text = SOURCE.read_text().replace('VARIANT_BUILD', f'Build {self.build}')
        for key, value in self.values.items():
            text = text.replace(f'VARIANT_{key}', str(value).lower())
        if broken:
            text = text.replace('let count =', 'if (old) throw new Error("broken build");\nlet count =')
        (self.project / 'main.tsx').write_text(text)

    def start(self, *arguments, source='main.tsx', program=None):
        log = self.project / f'log-{len(self.running)}'
        command = [program] if program else [ROOT / 'build/ziran-compile', 'run', source]
        with log.open('w') as output:
            process = subprocess.Popen(['stdbuf', '-oL', *command, *arguments], cwd=self.project,
                                       stdout=output, stderr=subprocess.STDOUT)
        process.log = log
        self.running.append(process)
        return process

    def windows(self):
        return subprocess.run(['xdotool', 'search', '--onlyvisible', '--class', f'^{self.name}$'],
                              capture_output=True, text=True).stdout.split()

    def end(self):
        for process in self.running:
            if process.poll() is None:
                process.terminate()
                process.wait(10)


def until(ready, what, *processes):
    end = time.monotonic() + 60
    while time.monotonic() < end:
        value = ready()
        if value:
            return value
        time.sleep(0.05)
    raise AssertionError((what, [(p.poll(), p.log.read_text()) for p in processes]))


def opened(app, process, text='start'):
    until(lambda: text in process.log.read_text(), f'{app.name}: {text}', *app.running)
    return until(app.windows, f'{app.name}: no window', *app.running)


def place(window):
    text = subprocess.check_output(['xdotool', 'getwindowgeometry', '--shell', window], text=True)
    values = dict(line.split('=') for line in text.split())
    return tuple(int(values[name]) for name in ('X', 'Y', 'WIDTH', 'HEIGHT'))


def check(folder):
    app = App(folder, 'keeps')
    first = app.start()
    window, = opened(app, first, 'start 0')
    icon = subprocess.check_output(['xprop', '-id', window, '-notype', '32c', '_NET_WM_ICON'])
    assert b'4294901760' in icon, icon[:200]  # opaque red: the icon of the project
    subprocess.run(['xdotool', 'windowmove', window, '150', '90', 'windowsize', window, '400', '300'],
                   check=True)
    # A window manager moves the frame there, and the window inside is a little further.
    until(lambda: place(window)[0] >= 150 and place(window)[2:] == (400, 300), 'place', first)
    time.sleep(0.5)
    there = place(window)
    again = app.start()
    assert again.wait(60) == 0 and first.poll() is None, again.log.read_text()
    assert app.windows() == [window]
    print('PASS the same build only shows its window, with the icon of the app')

    app.newer(broken=True)
    broken = app.start()
    assert broken.wait(60) != 0, broken.log.read_text()
    assert first.poll() is None and app.windows() == [window]
    print('PASS a build that fails to start leaves the old window')

    app.newer()
    second = app.start()
    opened(app, second, 'start 1')
    assert first.wait(60) == 0, first.log.read_text()
    window, = until(lambda: len(app.windows()) == 1 and app.windows(), 'one window', second)
    until(lambda: place(window) == there, f'the place {there}', second)
    assert 'asked' not in first.log.read_text()
    print('PASS a newer build takes the state and the place')

    app.newer()
    third, fourth = app.start(), app.start()
    until(lambda: sum(p.poll() is None for p in app.running) == 1, 'two starts at once',
          *app.running)
    assert second.poll() == 0 and len(app.windows()) == 1
    assert sorted(p.poll() is None for p in (third, fourth)) == [False, True]
    print('PASS two starts at once leave one window')
    app.end()

    for name, options, ends in (('closes', {'saves': False}, True),
                                ('stays', {'saves': False, 'refuses': True}, False),
                                ('several', {'several': True}, False)):
        app = App(folder, name, **options)
        first = app.start()
        opened(app, first)
        app.newer()
        second = app.start()
        opened(app, second, 'start 0')
        count = 1 if ends else 2
        until(lambda: len(app.windows()) == count, f'{name}: {count} windows', *app.running)
        assert (first.poll() is not None) == ends, name
        assert ('asked' in first.log.read_text()) == (name != 'several'), name
        app.end()
    print('PASS an app without a state closes, may refuse, and may have several windows')

    app = App(folder, 'other')
    first = app.start()
    opened(app, first)
    (app.project / 'page.tsx').write_text((app.project / 'main.tsx').read_text())
    page = app.start(source='page.tsx')
    until(lambda: 'start 0' in page.log.read_text(), 'the other program', page)
    time.sleep(1)
    assert first.poll() is None and page.poll() is None
    assert 'asked' not in first.log.read_text()
    app.end()
    print('PASS another program of the project is not the app')


def check_native(folder):
    """A native build and `ziran run` are the same app."""
    app = App(folder, 'native')
    program = folder / 'native-program'
    subprocess.run([ROOT / 'build/ziran-compile', 'build', 'main.tsx', '--target', 'native', '-o',
                    program], cwd=app.project, check=True, stdout=subprocess.DEVNULL)
    first = app.start(program=program)
    opened(app, first)
    second = app.start()
    opened(app, second, 'start 1')
    assert first.wait(60) == 0 and len(app.windows()) == 1, first.log.read_text()
    app.end()
    print('PASS a native build and ziran run are one app')


if __name__ == '__main__':
    if len(sys.argv) > 1:
        with tempfile.TemporaryDirectory(prefix='one-window-') as temporary:
            home = Path(temporary) / 'home'
            home.mkdir()
            os.environ.update(ZIRAN_ROOT=str(ROOT), XDG_DATA_HOME=str(home),
                              XMODIFIERS='@im=none', HARMONY_DESKTOP_RECOVERY='0')
            check_native(Path(temporary))
            check(Path(temporary))
            # A frame must not move the window that takes the place of another.
            manager = subprocess.Popen(['dbus-run-session', 'xfwm4', '--compositor=off'],
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                time.sleep(2)
                print('With a window manager:')
                check(Path(temporary) / 'managed')
            finally:
                manager.terminate()
                manager.wait(10)
    else:
        subprocess.run([ROOT / 'tools/private-display', sys.executable, __file__, '--private'], check=True,
                       env={k: v for k, v in os.environ.items() if k not in HIDDEN})
