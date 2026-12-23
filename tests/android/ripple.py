"""Hold a finger on each Pressable of ripple.tsx and compare the color it gets.

Run under the phone's lock: python3 tests/android/ripple.py SERIAL APK PACKAGE
The colors are those of React Native 0.88 with the same page on Android 9.
Fails for now: a ripple without a color shows nothing, instead of the one of the theme.
"""
import re
import subprocess
import sys
import time

SERIAL, APK, PACKAGE = sys.argv[1:4]
# The ripple's color when it has spread, over white. The last one has only an alpha.
COLORS = [(255, 127, 127), (255, 191, 191), (255, 127, 127), (127, 255, 127),
          (224, 224, 224), (255, 255, 255)]


def adb(*words, **more):
    return subprocess.run(['adb', '-s', SERIAL, *words], check=True, capture_output=True,
                          timeout=60, **more).stdout


def screen():
    raw = adb('exec-out', 'screencap')
    width, height = (int.from_bytes(raw[at:at + 4], 'little') for at in (0, 4))
    pixels = raw[len(raw) - width * height * 4:]
    return width, lambda x, y: tuple(pixels[(y * width + x) * 4:][:3])


def main():
    adb('install', '-r', '-t', APK)
    try:
        adb('logcat', '-c')
        adb('shell', 'am', 'start', '-n', PACKAGE + '/com.ziran.app.ZxActivity')
        end = time.time() + 30
        while b'ready' not in adb('logcat', '-d', '-v', 'raw'):
            assert time.time() < end, 'the page did not start'
            time.sleep(0.5)
        time.sleep(1)
        density = int(adb('shell', 'wm', 'density').split()[-1]) / 160
        stable = re.search(rb'mStable=\[\d+,(\d+)\]', adb('shell', 'dumpsys', 'window', 'displays'))
        top = int(stable.group(1))
        for index, want in enumerate(COLORS):
            y = round(top + (50 + index * 90) * density)
            held = subprocess.Popen(['adb', '-s', SERIAL, 'shell', 'input', 'swipe',
                                     '360', str(y), '360', str(y), '2500'])
            time.sleep(2)
            _, at = screen()
            found = at(340, y)
            held.wait(20)
            assert all(abs(a - b) <= 3 for a, b in zip(found, want)), (index, found, want)
        time.sleep(1)
        _, at = screen()
        assert at(340, round(top + 50 * density)) == (255, 255, 255), 'a ripple stayed'
        print('PASS the ripples of Pressable')
    finally:
        adb('uninstall', PACKAGE)


main()
