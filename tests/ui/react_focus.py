"""React Native text fields report focus, blur and the end of editing once per change.

A view that lets touches through covers the fields. The program moves the focus itself, then the test clicks and presses keys on a private
display.
"""
import ctypes
import os
from pathlib import Path
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = ['timeout', '340', 'stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
           'modules/react/tests/focus.tsx']


def inside():
    x = ctypes.CDLL('libX11.so.6')
    xtst = ctypes.CDLL('libXtst.so.6')
    x.XOpenDisplay.restype = ctypes.c_void_p
    x.XFlush.argtypes = [ctypes.c_void_p]
    x.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
    xtst.XTestFakeMotionEvent.argtypes = [ctypes.c_void_p] + [ctypes.c_int] * 3 + [ctypes.c_ulong]
    for fake in (xtst.XTestFakeButtonEvent, xtst.XTestFakeKeyEvent):
        fake.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
    display = x.XOpenDisplay(None)
    app = subprocess.Popen(PROGRAM, cwd=ROOT, stdout=subprocess.PIPE, bufsize=0)
    try:
        check_focus(app, x, xtst, display)
    finally:
        app.terminate()
        app.wait(20)


def check_focus(app, x, xtst, display):
    os.set_blocking(app.stdout.fileno(), False)

    def lines(until=None):
        """The reports until one says UNTIL, or until nothing has come for a second."""
        text, end = '', time.monotonic() + (300 if until else 1)
        while time.monotonic() < end and not (until and until in text):
            more = app.stdout.read()
            if more == b'':
                raise AssertionError(('focus app exited', app.poll(), text))
            if more:
                text += more.decode()
                end = max(end, time.monotonic() + 1)
            time.sleep(0.02)
        return text.splitlines()

    def click(y):
        xtst.XTestFakeMotionEvent(display, -1, 100, y, 0)
        xtst.XTestFakeButtonEvent(display, 1, 1, 0)
        xtst.XTestFakeButtonEvent(display, 1, 0, 0)
        x.XFlush(display)

    def key(symbol):
        code = x.XKeysymToKeycode(display, symbol)
        xtst.XTestFakeKeyEvent(display, code, 1, 0)
        xtst.XTestFakeKeyEvent(display, code, 0, 0)
        x.XFlush(display)

    def expect(step, found, *wanted):
        assert found == list(wanted), (step, found)

    expect('by command', lines('ready'), 'one focus one', 'one blur one', 'one end one',
           'two focus two', 'two blur two', 'two end two', 'ready')
    click(20)
    expect('click', lines(), 'one focus one')
    click(20)
    expect('click again', lines())
    key(0xff57)  # End
    key(ord('x'))
    expect('type', lines())
    key(0xff0d)  # Return
    expect('return', lines(), 'one submit onex', 'one blur onex', 'one end onex', 'two focus two')
    key(0xff09)  # Tab
    expect('tab', lines(), 'two blur two', 'two end two', 'three focus three')
    key(0xff57)
    for letter in 'abcd':
        key(ord(letter))
    key(0xff0d)
    expect('return without blur', lines(), 'three submit')
    click(150)
    expect('outside', lines(), 'three blur threeab', 'three end threeab')


if '--inside' in sys.argv:
    inside()
    sys.exit()
env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT), XMODIFIERS='@im=none')
subprocess.run([ROOT / 'tools/private-display', sys.executable, __file__, '--inside'],
               cwd=ROOT, env=env, check=True, timeout=360)
print('PASS focus: by command, click, Return and Tab, once per change')
