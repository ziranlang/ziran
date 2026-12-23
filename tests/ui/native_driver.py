"""Animations with useNativeDriver keep moving while the program is busy.

The program blocks for 200 of every 500 ms. The test reads the window of a private
display every few milliseconds and follows each box. It also stops one in the middle
and presses one that is moving.
"""
import argparse
import ctypes
import math
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[2]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--inside', help=argparse.SUPPRESS)
p.add_argument('--print', action='store_true', help='also list every position')
args = p.parse_args()
rows = {'linear': 0, 'eased': 30, 'spring': 60, 'fade': 90, 'program': 120,
        'stopped': 150, 'pressed': 180, 'looped': 210,
        'placed': 240}


class Image(ctypes.Structure):
    _fields_ = [('width', ctypes.c_int), ('height', ctypes.c_int), ('xoffset', ctypes.c_int),
                ('format', ctypes.c_int), ('data', ctypes.POINTER(ctypes.c_ubyte)),
                ('byte_order', ctypes.c_int), ('bitmap_unit', ctypes.c_int),
                ('bitmap_bit_order', ctypes.c_int), ('bitmap_pad', ctypes.c_int),
                ('depth', ctypes.c_int), ('bytes_per_line', ctypes.c_int),
                ('bits_per_pixel', ctypes.c_int)]


def inside(image):
    x = ctypes.CDLL('libX11.so.6')
    xtst = ctypes.CDLL('libXtst.so.6')
    x.XOpenDisplay.restype = ctypes.c_void_p
    x.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
    x.XDefaultRootWindow.restype = ctypes.c_ulong
    x.XGetImage.restype = ctypes.POINTER(Image)
    x.XGetImage.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_int,
                            ctypes.c_uint, ctypes.c_uint, ctypes.c_ulong, ctypes.c_int]
    x.XDestroyImage.argtypes = [ctypes.POINTER(Image)]
    x.XFlush.argtypes = [ctypes.c_void_p]
    xtst.XTestFakeMotionEvent.argtypes = [ctypes.c_void_p] + [ctypes.c_int] * 3 + [ctypes.c_ulong]
    xtst.XTestFakeButtonEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int,
                                          ctypes.c_ulong]
    display = x.XOpenDisplay(None)
    screen = x.XDefaultRootWindow(display)
    app = subprocess.Popen([str(root / 'build/ziran-compile'), 'run', image],
                           stdout=subprocess.PIPE, text=True)
    seen = []

    def look():
        now = time.monotonic() * 1000
        grab = x.XGetImage(display, screen, 0, 0, 340, 260, 0xffffffff, 2)
        data, line = grab.contents.data, grab.contents.bytes_per_line
        places = {}
        for name, top in rows.items():
            at = (top + 10) * line
            red = ctypes.string_at(ctypes.addressof(data.contents) + at, 340 * 4)[2::4]
            total = sum(red)
            # The centre of the red pixels, with the part of a pixel at the edges.
            places[name] = (sum(i * v for i, v in enumerate(red)) / total - 9.5
                            if total else None)
            if name == 'fade':
                places[name] = red[10]
        x.XDestroyImage(grab)
        return now, places

    # The first start may have to build the runner.
    end, start, press = time.monotonic() + 240, None, 0
    while time.monotonic() < end:
        now, places = look()
        if start is None and (places['linear'] or 0) > 0.5:
            start = now - places['linear'] * 10
        if start is not None:
            seen.append((now - start, places))
            # In the middle of a pause of the program.
            if not press and now - start > 2100 and frozen(seen):
                press = 1
                xtst.XTestFakeMotionEvent(display, -1, round(places['pressed']) + 12, 190, 0)
                xtst.XTestFakeButtonEvent(display, 1, 1, 0)
                xtst.XTestFakeButtonEvent(display, 1, 0, 0)
                x.XFlush(display)
            if now - start > 4200:
                break
        time.sleep(0.004)
    app.terminate()
    output = app.communicate()[0]
    assert start is not None, 'nothing moved'
    assert press, 'found no pause of the program to press in'
    check(seen, output)


def frozen(seen):
    """The box that the program moves has rested for 100 ms."""
    now, places = seen[-1]
    past = [p for t, p in seen if t <= now - 100]
    return past and past[-1]['program'] == places['program'] < 299


def spring(t):
    """RN's spring from 0 to 200 with stiffness 6, damping 2 and mass 1."""
    speed, drag = math.sqrt(6), 2 / (2 * math.sqrt(6))
    turn = speed * math.sqrt(1 - drag * drag)
    t = max(t, 0) / 1000
    return 200 - math.exp(-drag * speed * t) * (
        drag * speed / turn * 200 * math.sin(turn * t) + 200 * math.cos(turn * t))


def rest(seen, name, before):
    """The longest time NAME stayed in one place."""
    longest = since = 0
    last = None
    for t, places in seen:
        if t > before:
            break
        if last is None or abs(places[name] - last) > 0.05:
            last, since = places[name], t
        longest = max(longest, t - since)
    return longest


def check(seen, output):
    if args.print:
        for t, places in seen:
            print(f'{t:7.1f}', *(f'{name} {value:6.1f}' for name, value in places.items()
                                 if value is not None))
    print(output, end='')
    still = {name: rest(seen, name, 2900) for name in ('linear', 'program')}
    still['eased'] = rest([s for s in seen if 300 < s[0]], 'eased', 2700)
    still['fade'] = rest(seen, 'fade', 2900)
    print('longest rest in ms:', {name: round(value) for name, value in still.items()})
    back = {}
    for name in ('linear', 'eased', 'program', 'stopped', 'pressed'):
        most = 0
        back[name] = 0
        for _, places in seen:
            most = max(most, places[name])
            back[name] = max(back[name], most - places[name])
    print('largest step back in px:', {name: round(value, 2) for name, value in back.items()})
    # On a busy computer a picture can be late as a whole. The linear box, which moves
    # 1 px in 10 ms, tells which moment a picture shows. All its boxes must agree.
    shown = [(places['linear'] * 10, places) for _, places in seen if places['linear'] < 299]
    curve = max(abs(places['spring'] - spring(t)) for t, places in shown)
    print(f'spring: at most {curve:.1f} px from its curve')
    # The far end and the start of the loop are the same moment. Leave a frame there.
    loop = max(abs(places['looped'] - t % 600 / 10) for t, places in shown
               if 60 < t % 600 < 540)
    print(f'loop: at most {loop:.1f} px from its line')
    late = statistics.median(abs(places['linear'] - min(t, 3000) / 10) for t, places in seen)
    print(f'linear: mostly within {late:.1f} px of its line')
    assert still['program'] > 150, 'the program was never busy, so this tests nothing'
    assert max(still['linear'], still['eased'], still['fade']) < 80, 'an animation stalled'
    # The window and the program can round the same place to neighbouring pixels.
    assert max(back.values()) < 1.5, 'a box moved back'
    assert curve < 8, 'the spring left its curve'
    assert loop < 5, 'the loop lost its time'
    assert seen[-1][1]['placed'] == 250, 'setValue did not hold'
    assert late < 8, 'the linear box left its line'
    stopped = [float(line.split()[1]) for line in output.splitlines()
               if line.startswith('stopped ')]
    assert len(stopped) == 1 and abs(seen[-1][1]['stopped'] - stopped[0]) < 0.6, stopped
    assert output.count('pressed') == 1, 'the press missed the moving box'
    for name in ('touched', 'pressed'):
        at = [line.split()[1:] for line in output.splitlines() if line.startswith(name)]
        assert len(at) == 1 and float(at[0][1]) == 10, (name, at)
        # The box moves on under the finger that is lifted.
        assert name == 'pressed' or 0 <= float(at[0][0]) < 20, (name, at)
    assert abs(seen[-1][1]['linear'] - 300) < 0.1 and seen[-1][1]['fade'] == 0
    print('native driver: animations kept moving, stopped in place and took a press')


if args.inside:
    inside(args.inside)
    sys.exit()
env = dict(os.environ)
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
env.update(HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none', LC_ALL='C.UTF-8',
           LIBGL_ALWAYS_SOFTWARE='1', ZIRAN_ROOT=str(root))
with tempfile.TemporaryDirectory(prefix='ziran-native-driver-') as directory:
    image = str(Path(directory) / 'driver.zx')
    subprocess.run([str(root / 'build/ziran-compile'), 'build', 'tests/ui/native_driver.tsx',
                    '-o', image], cwd=root, env=env, check=True)
    command = [sys.executable, __file__, '--inside', image] + ['--print'] * args.print
    sys.exit(subprocess.run([root / 'tools/private-display', '-s', '-screen 0 340x280x24 -nolisten tcp',
                             *command], cwd=root, env=env, timeout=180).returncode)
