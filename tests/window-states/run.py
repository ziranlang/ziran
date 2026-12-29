"""Drive native window states through a real window manager on a private display."""
import ctypes
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
RUNNER = ROOT / 'build/ziran-run'


def output(*args):
    return subprocess.run(args, capture_output=True, text=True, timeout=10).stdout


def wait_for(read, accept):
    end = time.monotonic() + 6
    while not accept(value := read()):
        assert time.monotonic() < end, value
        time.sleep(.04)
    return value


def press(key):
    subprocess.run(['xdotool', 'key', key], check=True, timeout=5)


class Bells:
    """Listens for the bell of the X server."""

    def __init__(self):
        self.lib = lib = ctypes.CDLL('libX11.so.6')
        lib.XOpenDisplay.restype = ctypes.c_void_p
        self.display = display = ctypes.c_void_p(lib.XOpenDisplay(None))
        self.base = ctypes.c_int()
        unused = [ctypes.byref(ctypes.c_int()) for _ in range(4)]
        assert lib.XkbQueryExtension(display, unused[0], ctypes.byref(self.base), *unused[1:])
        core_keyboard, bell = ctypes.c_uint(0x100), ctypes.c_ulong(1 << 8)
        assert lib.XkbSelectEvents(display, core_keyboard, bell, bell)
        lib.XSync(display, 0)

    def wait(self):
        event = (ctypes.c_int * 48)()
        wait_for(lambda: self.lib.XPending(self.display), bool)
        self.lib.XNextEvent(self.display, event)
        assert event[0] == self.base.value, event[0]
        self.lib.XCloseDisplay(self.display)


class App:
    def __init__(self, *arguments, **environment):
        search = lambda: set(output('xdotool', 'search', '--class', 'org.ziran.States').split())
        earlier = search()
        self.process = subprocess.Popen([RUNNER, image, *arguments],
                                        env=dict(os.environ, **environment))
        self.window = max(wait_for(lambda: search() - earlier, bool), key=int)

    def title(self):
        return output('xdotool', 'getwindowname', self.window).strip()

    def state(self, bits):
        wait_for(self.title, lambda title: title.startswith(f'State {bits} '))

    def properties(self):
        return output('xprop', '-id', self.window)

    def has(self, *parts):
        return wait_for(self.properties, lambda text: all(part in text for part in parts))

    def lacks(self, *parts):
        return wait_for(self.properties, lambda text: not any(part in text for part in parts))

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.process.terminate()
        self.process.wait(timeout=5)


def check():
    # The app moves itself from an unusable display to the one it names.
    with App(STATES_DISPLAY=os.environ['DISPLAY'], DESKTOP_STARTUP_ID='inherited') as app:
        app.state('001')
        assert app.title() == f'State 001 full clean {os.environ["DISPLAY"]}', app.title()
        app.has('WM_WINDOW_ROLE(STRING) = "states-role"', '_NET_STARTUP_ID(UTF8_STRING) = "test',
                '_NET_WM_USER_TIME(CARDINAL) = 77', 'window state: Normal')
        press('f')
        app.state('011')
        app.has('_NET_WM_STATE_FULLSCREEN')
        press('f')
        app.state('001')
        press('m')
        app.state('101')
        # Withdrawing must not lose the state or the decorations.
        press('h')
        wait_for(app.properties, lambda text: 'window state: Withdrawn' in text)
        app.has('window state: Normal', '_NET_WM_STATE_MAXIMIZED_VERT')
        app.state('101')
        press('m')
        app.state('001')
        frame = r'_NET_FRAME_EXTENTS\(CARDINAL\) = (\d+), (\d+), (\d+), (\d+)'
        assert re.search(frame, app.properties())[3] != '0'
        press('c')
        wait_for(app.properties, lambda text: re.search(frame, text)[3] == '0')
        press('s')
        wait_for(app.properties, lambda text: re.search(frame, text)[3] != '0')
        press('a')
        app.has('_NET_WM_STATE_ABOVE')
        press('n')
        app.lacks('_NET_WM_STATE_ABOVE')
        press('p')
        app.has('_NET_WM_WINDOW_OPACITY(CARDINAL) = 2147483647')
        place = re.findall(r'Absolute upper-left [XY]: +(-?\d+)', output('xwininfo', '-id', app.window))
        wait_for(app.title, lambda text: text.endswith(f' at {",".join(place)}'))
        # The bell rings, and the waiting window asks for attention until it has the focus.
        bells = Bells()
        press('u')
        bells.wait()
        app.has('window state: Iconic', 'urgency hint bit is set')
        subprocess.run(['xdotool', 'windowactivate', app.window], check=True, timeout=5)
        app.lacks('urgency hint bit is set')
        press('i')
        app.has('window state: Iconic')
    with App('plain', 'minimized', DESKTOP_STARTUP_ID='launch_TIME88') as app:
        text = app.has('window state: Iconic', '_NET_STARTUP_ID(UTF8_STRING) = "launch_TIME88"')
        assert 'WM_WINDOW_ROLE' not in text
        app.state('000 full clean')
    with App('plain', 'utility') as app:
        app.state('001')
        app.has('_NET_WM_STATE_STICKY', '_NET_WM_STATE_SKIP_TASKBAR', '_NET_WM_STATE_SKIP_PAGER',
                '_NET_WM_STATE_ABOVE')
        press('h')
        wait_for(app.properties, lambda text: 'window state: Withdrawn' in text)
        app.has('window state: Normal', '_NET_WM_STATE_STICKY', '_NET_WM_STATE_ABOVE')
        app.state('001')
    print('Fullscreen, frames, visibility, stacking, roles and startup IDs passed under xfwm4')


def composited():
    lib = ctypes.CDLL('libX11.so.6')
    lib.XOpenDisplay.restype = ctypes.c_void_p
    display = ctypes.c_void_p(lib.XOpenDisplay(None))
    owner = lib.XGetSelectionOwner(display, lib.XInternAtom(display, b'_NET_WM_CM_S0', 0))
    lib.XCloseDisplay(display)
    return owner


def check_glass():
    """A see-through window mixes with the windows below it."""
    def pixel(x, y):
        text = output('import', '-window', 'root', '-depth', '8', '-crop', f'1x1+{x}+{y}', 'txt:-')
        return tuple(int(part, 16) for part in re.findall(r'#([0-9A-F]{2})([0-9A-F]{2})([0-9A-F]{2})', text)[0])

    with App('plain') as below:
        below.has('window state: Normal')
        with App('plain', 'glass') as glass:
            glass.has('window state: Normal')
            assert 'Depth: 32' in output('xwininfo', '-id', glass.window)
            wait_for(glass.title, lambda title: ' glass ' in title)
            assert ' glass ' not in below.title()
            for app in below, glass:
                subprocess.run(['xdotool', 'windowmove', app.window, '100', '100'], check=True, timeout=5)
            # Both windows draw the panel, so a quarter of the white is left in it.
            wait_for(lambda: (pixel(300, 250), pixel(300, 305)),
                     lambda seen: seen[1] == (255, 255, 255) and seen[0][0] == 255
                     and all(abs(part - 64) < 3 for part in seen[0][1:]))
    print('A transparent window mixed with the window below it')


if len(sys.argv) > 1:
    image = sys.argv[1]
    manager = subprocess.Popen(['xfwm4', '--compositor=off'], stderr=subprocess.DEVNULL)
    try:
        wait_for(lambda: output('xprop', '-root', '_NET_SUPPORTING_WM_CHECK'), lambda text: '0x' in text)
        check()
        manager.terminate()
        manager.wait(timeout=5)
        subprocess.run(['xfconf-query', '-c', 'xfwm4', '-p', '/general/use_compositing',
                        '-n', '-t', 'bool', '-s', 'true'], check=True, timeout=5)
        manager = subprocess.Popen('xfwm4', stderr=subprocess.DEVNULL)
        wait_for(composited, bool)
        check_glass()
    finally:
        manager.terminate()
        manager.wait(timeout=5)
else:
    subprocess.run(['make', '-s', 'build/ziran-run', 'build/zx-view.so'], cwd=ROOT, check=True)
    with tempfile.TemporaryDirectory(prefix='zx-states-') as home:
        app = Path(home, 'states.zx')
        subprocess.run([ROOT / 'ziran', 'build', ROOT / 'tests/window-states/app.tsx', '-o', app],
                       check=True, stdout=subprocess.DEVNULL)
        env = dict(os.environ, HOME=home, XDG_CONFIG_HOME=home, HARMONY_DESKTOP_RECOVERY='0')
        for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                     'DESKTOP_STARTUP_ID'):
            env.pop(name, None)
        # The session services of xfwm4 log to stderr even when all is well.
        result = subprocess.run(
            ['xvfb-run', '-a', 'dbus-run-session', '--', sys.executable, __file__, app],
            cwd=ROOT, env=env, stderr=subprocess.PIPE, text=True, timeout=90)
        if result.returncode:
            sys.exit(result.stderr)
