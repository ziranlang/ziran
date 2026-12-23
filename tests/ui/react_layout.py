"""React Native's onLayout runs when a view mounts and when its place changes.

The test presses two areas of the program on a private display: one makes the first
view taller, the other removes a view and brings it back.
"""
import argparse
import ctypes
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[2]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--inside', help=argparse.SUPPRESS)
args = p.parse_args()
# Each kind of view, its place below the first one, its width and its height.
kinds = [('gone', 0, 300, 5), ('Pressable', 5, 300, 11), ('Pressable style', 16, 300, 12),
         ('TouchableOpacity', 28, 300, 13), ('TouchableHighlight', 41, 300, 14),
         ('TouchableWithoutFeedback', 55, 300, 15), ('ScrollView', 70, 300, 16),
         ('FlatList', 86, 300, 17), ('SectionList', 103, 300, 18), ('Text', 121, 300, 19),
         ('TextInput', 140, 300, 21), ('Image', 161, 22, 22)]


def report(name, y, width, height, x=0):
    return f'{name} {x} {y} {width} {height}'


def views(top, without=()):
    return {report(name, top + y, w, h) for name, y, w, h in kinds if name not in without}


def inside(image):
    x = ctypes.CDLL('libX11.so.6')
    xtst = ctypes.CDLL('libXtst.so.6')
    x.XOpenDisplay.restype = ctypes.c_void_p
    x.XFlush.argtypes = [ctypes.c_void_p]
    xtst.XTestFakeMotionEvent.argtypes = [ctypes.c_void_p] + [ctypes.c_int] * 3 + [ctypes.c_ulong]
    xtst.XTestFakeButtonEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int,
                                          ctypes.c_ulong]
    display = x.XOpenDisplay(None)
    log = Path(image + '.txt')
    with log.open('w') as out:
        app = subprocess.Popen([str(root / 'build/ziran-compile'), 'run', image], stdout=out)

    def lines(count):
        """The program's reports, once COUNT are there and nothing follows."""
        end = time.monotonic() + 60
        while time.monotonic() < end:
            found = log.read_text().splitlines()
            if len(found) >= count:
                time.sleep(1)
                assert app.poll() is None, 'the program ended'
                return log.read_text().splitlines()
            time.sleep(0.02)
        raise AssertionError(f'expected {count} reports, got: {found}')

    def press(y):
        xtst.XTestFakeMotionEvent(display, -1, 100, y, 0)
        xtst.XTestFakeButtonEvent(display, 1, 1, 0)
        xtst.XTestFakeButtonEvent(display, 1, 0, 0)
        x.XFlush(display)

    def expect(step, before, wanted):
        found = [line for line in lines(len(before) + len(wanted))[len(before):]
                 if not line.startswith('render')]
        assert sorted(found) == sorted(wanted), (step, set(found) ^ set(wanted), found)

    # Controls take 40 pixels; the second view and the text take 50 more.
    expect('open', [], {report('first', 40, 300, 20), report('second', 60, 288, 30, 12)}
           | views(110)
           # Its picture tells, at the corner of its box, so it never moves.
           | {report('ImageBackground', 0, 300, 23)})
    before = lines(1)
    assert before[-1] == 'render 288', before[-3:]
    press(10)
    expect('taller', before, {report('first', 40, 300, 26), report('second', 66, 288, 30, 12)}
           | views(116))
    before = lines(1)
    press(30)
    expect('removed', before, views(111, without=('gone',)))
    before = lines(1)
    press(30)
    expect('back', before, views(116))
    app.terminate()
    app.wait()


if args.inside:
    inside(args.inside)
    sys.exit()
env = dict(os.environ)
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
env.update(HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none', LC_ALL='C.UTF-8')
with tempfile.TemporaryDirectory(prefix='ziran-react-layout-') as directory:
    image = Path(directory) / 'layout.zx'
    subprocess.run([str(root / 'build/ziran-compile'), 'build',
                    'modules/react/tests/onlayout.tsx', '-o', str(image)],
                   cwd=root, env=env, check=True)
    subprocess.run([root / 'tools/private-display', '-s', '-screen 0 640x700x24', sys.executable, __file__,
                    '--inside', str(image)], cwd=root, env=env, check=True, timeout=240)
print('PASS onLayout: every kind of view, on mount, on change and after a return')
