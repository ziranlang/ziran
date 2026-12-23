"""A new font size of the system reaches a React Native app that runs.

Run under the phone's lock: python3 tests/android/font-size.py SERIAL APK PACKAGE
The phone gets its own size back at the end.
"""
import subprocess
import sys
import time

SERIAL, APK, PACKAGE = sys.argv[1:4]


def adb(*words):
    return subprocess.run(['adb', '-s', SERIAL, *words], check=True, capture_output=True,
                          timeout=60, text=True).stdout


def text(size):
    end = time.time() + 30
    while time.time() < end:
        for line in adb('logcat', '-d', '-v', 'raw').splitlines():
            words = line.split()
            if len(words) == 3 and words[:2] == ['text', size]:
                return int(words[2])
        time.sleep(0.5)
    raise AssertionError(f'no text with size {size}')


before = adb('shell', 'settings', 'get', 'system', 'font_scale').strip()
adb('install', '-r', '-t', APK)
try:
    adb('shell', 'settings', 'put', 'system', 'font_scale', '1.0')
    adb('logcat', '-c')
    adb('shell', 'am', 'start', '-n', PACKAGE + '/com.ziran.app.ZxActivity')
    small = text('1.00')
    adb('shell', 'settings', 'put', 'system', 'font_scale', '1.3')
    large = text('1.30')
    assert 1.2 < large / small < 1.4, (small, large)
    print('PASS a new font size reaches the running app', small, large)
finally:
    if before == 'null':
        adb('shell', 'settings', 'delete', 'system', 'font_scale')
    else:
        adb('shell', 'settings', 'put', 'system', 'font_scale', before)
    adb('uninstall', PACKAGE)
