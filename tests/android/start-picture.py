#!/usr/bin/env python3
"""start-picture.py SERIAL [--rotate]: Android's start picture stays until the first real one.

An app and a LÖVE game that need six seconds to start are filmed on the given test
device, which must be awake and unlocked. That is longer than the window may
wait, so the app's own copy of the picture has to follow. Both are removed again.

Before Android 12 the start picture is only the window's background, which has to show
the app's icon and must not turn black. Passed on Android 9 (Moto e6 play), and on Android 12 and 15 emulators in
December 2026. Android 12 or later has to be tested again when such a device exists.
Only --rotate changes a setting of the device, the rotation, and puts it back.
"""
from pathlib import Path
import os
import re
import struct
import subprocess
import sys
import tempfile
import time
import zlib

ROOT = Path(__file__).resolve().parents[2]
PACKAGE = 'org.ziranlang.test.start'
SECONDS = 6
ROTATE = '--rotate' in sys.argv[2:]
PROGRAMS = {
    'main.tsx': ('ZxActivity', '''const end = Date.now() + %d;
while (Date.now() < end) {}
export default (
  <window title="Start" w={320} h={200} bg="#00a040">
    <div padding={20}><h1 color="#fff">ready</h1></div>
  </window>
);
''' % (SECONDS * 1000)),
    'main.lua': ('LoveActivity', '''local start = love.timer.getTime() + %d
while love.timer.getTime() < start do end
function love.draw() love.graphics.clear(0, 160 / 255, 64 / 255) end
''' % SECONDS),
}


def adb(*args):
    return subprocess.run(['adb', '-s', sys.argv[1], *args], timeout=90,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout


def shell(*args):
    return adb('shell', *args).decode(errors='replace').strip()


def icon():
    """A red square."""
    def chunk(kind, data):
        check = zlib.crc32(kind + data)
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', check)
    side = 512
    rows = (b'\0' + b'\xd0\x20\x20' * side) * side
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>2I5B', side, side, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))


def build(folder, name, text):
    (folder / 'ziran.toml').touch()
    (folder / name).write_text(text)
    (folder / 'assets').mkdir()
    (folder / 'assets/icon.png').write_bytes(icon())
    stock = 'LoveManifest.xml' if name.endswith('.lua') else 'ZxManifest.xml'
    manifest = (ROOT / 'android' / stock).read_text()
    (folder / 'manifest.xml').write_text(
        manifest.replace('<application ', '<application android:icon="@drawable/icon" ', 1))
    apk = folder / (name + '.apk')
    result = subprocess.run(
        ['sh', 'android/build.sh', 'build', folder / name], cwd=ROOT, text=True,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        env={**os.environ, 'ZIRAN_ANDROID_ABIS': shell('getprop', 'ro.product.cpu.abi'),
             'ZIRAN_ANDROID_MANIFEST': str(folder / 'manifest.xml'),
             'ZIRAN_ANDROID_PACKAGE': PACKAGE, 'ZIRAN_ANDROID_APK': str(apk)})
    assert result.returncode == 0, result.stdout[-2000:]
    return apk


def look():
    """What the screen shows: page, picture, empty, black or other."""
    data = adb('exec-out', 'screencap')
    width, height = struct.unpack('<2I', data[:8])
    pixels = len(data) - width * height * 4

    def at(x, y):
        start = pixels + (int(y * height) * width + int(x * width)) * 4
        return data[start:start + 3]

    def near(a, b):
        return all(abs(p - q) < 12 for p, q in zip(a, b))
    # The icon covers the middle. Look around it and at several places on it.
    around = [at(x, y) for x, y in ((.1, .3), (.9, .3), (.1, .7), (.9, .7))]
    middle = [at(.5 + dx, .5 + dy) for dx in (-.06, 0, .06) for dy in (-.03, 0, .03)]
    if not all(near(p, around[0]) for p in around):
        return 'other'
    if near(around[0], (0, 160, 64)):
        return 'page'
    if near(around[0], (0, 0, 0)):
        return 'black'
    return 'empty' if all(near(p, around[0]) for p in middle) else 'picture'


def film(seconds, until=None):
    start, seen = time.monotonic(), []
    while time.monotonic() - start < seconds and (not seen or seen[-1][1] != until):
        seen.append((round(time.monotonic() - start, 1), look()))
    return seen


def start(activity):
    adb('logcat', '-c')
    shell('am', 'start', '-n', f'{PACKAGE}/com.ziran.app.{activity}')


def stop():
    shell('input', 'keyevent', 'KEYCODE_HOME')
    time.sleep(1)
    shell('am', 'force-stop', PACKAGE)
    time.sleep(1)


def unresponsive():
    log = adb('logcat', '-d', '-s', 'ActivityManager:E', 'WindowManager:I').decode(errors='replace')
    return [line for line in log.splitlines() if re.search(r'ANR in .*' + re.escape(PACKAGE), line)]


def check(activity):
    # Android 12 draws the icon for a start by the system. The plain shell gets a colour.
    icon = int(shell('getprop', 'ro.build.version.sdk')) < 31 or shell('id', '-u') == '0'
    for _ in range(3):
        start(activity)
        seen = film(40, 'page')
        looks = [name for _, name in seen]
        assert looks[-1] == 'page' and 'black' not in looks, seen
        if icon:
            assert 'picture' in looks, seen
            assert 'empty' not in looks[looks.index('picture'):], seen
        stop()
    print(activity, 'start:', *(f'{t}:{name}' for t, name in seen))

    start(activity)
    time.sleep(1)
    shell('input', 'keyevent', 'KEYCODE_BACK')
    film(SECONDS + 8)
    assert not unresponsive(), unresponsive()
    stop()

    start(activity)
    film(40, 'page')
    shell('input', 'keyevent', 'KEYCODE_HOME')
    time.sleep(2)
    start(activity)
    again = film(4)
    turned = []
    if ROTATE:
        shell('settings', 'put', 'system', 'user_rotation', '1')
        turned = film(5)
    for seen in filter(None, (again, turned)):
        looks = [name for _, name in seen]
        # Android itself can show black for a moment while it turns the screen.
        assert looks[-1] == 'page' and 'picture' not in looks, seen
    if ROTATE:
        shell('settings', 'put', 'system', 'user_rotation', '0')
    stop()


rotation = [(name, shell('settings', 'get', 'system', name))
            for name in ('accelerometer_rotation', 'user_rotation') if ROTATE]
try:
    if ROTATE:
        shell('settings', 'put', 'system', 'accelerometer_rotation', '0')
    for name, (activity, text) in PROGRAMS.items():
        with tempfile.TemporaryDirectory(prefix='ziran-start-') as folder:
            apk = build(Path(folder), name, text)
            installed = adb('install', '-r', str(apk))
            assert b'Success' in installed, installed
        check(activity)
        adb('uninstall', PACKAGE)
finally:
    adb('uninstall', PACKAGE)
    for name, value in rotation:
        shell('settings', *(['delete', 'system', name] if value == 'null'
                            else ['put', 'system', name, value]))
print('start picture: stays until the first page, lets Back pass and does not return')
