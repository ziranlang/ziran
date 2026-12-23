"""Focus that a program moves shows a ring after a key and none after a click."""
import ctypes
import os
from pathlib import Path
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = [ROOT / 'build/ziran-compile', 'run', 'tests/ui/focus_ring.tsx']
PLAIN, FOCUS, RING = 0xffffff, 0x00ff00, 0xff0000


def inside():
    x = ctypes.CDLL('libX11.so.6')
    xtst = ctypes.CDLL('libXtst.so.6')
    x.XOpenDisplay.restype = x.XGetImage.restype = ctypes.c_void_p
    x.XDefaultRootWindow.restype = x.XGetPixel.restype = ctypes.c_ulong
    x.XDefaultRootWindow.argtypes = x.XFlush.argtypes = [ctypes.c_void_p]
    x.XGetImage.argtypes = [ctypes.c_void_p, ctypes.c_ulong] + [ctypes.c_int] * 2 + [
        ctypes.c_uint] * 2 + [ctypes.c_ulong, ctypes.c_int]
    x.XGetPixel.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
    x.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
    xtst.XTestFakeMotionEvent.argtypes = [ctypes.c_void_p] + [ctypes.c_int] * 3 + [ctypes.c_ulong]
    for fake in (xtst.XTestFakeButtonEvent, xtst.XTestFakeKeyEvent):
        fake.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
    display = x.XOpenDisplay(None)
    root = x.XDefaultRootWindow(display)
    app = subprocess.Popen(PROGRAM, cwd=ROOT)

    def expect(step, *wanted):
        end, found = time.monotonic() + (400 if step == 'start' else 10), None
        while time.monotonic() < end:
            found = tuple(x.XGetPixel(x.XGetImage(display, root, 20, y, 1, 1, ~0 & 0xffffffff, 2),
                                      0, 0) & 0xffffff for y in (20, 120, 220))
            if found == wanted:
                return
            time.sleep(0.1)
        raise AssertionError((step, [hex(c) for c in found]))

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

    expect('start', PLAIN, PLAIN, PLAIN)
    click(50)
    expect('focus after a click', PLAIN, FOCUS, PLAIN)
    key(ord('a'))
    expect('focus after a key', PLAIN, PLAIN, RING)
    click(50)
    expect('a click again', PLAIN, FOCUS, PLAIN)
    app.terminate()
    app.wait(20)


if '--inside' in sys.argv:
    inside()
    sys.exit()
env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT), XMODIFIERS='@im=none')
subprocess.run([ROOT / 'tools/private-display', sys.executable, __file__, '--inside'],
               cwd=ROOT, env=env, check=True, timeout=500)
print('PASS focus ring: after a key, not after a click')
