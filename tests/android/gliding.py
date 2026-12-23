#!/usr/bin/env python3
"""Lists tell of a drag and a glide in React Native's order, and end where it ends.

Usage: gliding.py SERIAL APK, with APK built from gliding.tsx for
org.ziranlang.gliding. The app is removed afterwards.
"""
import re
import subprocess
import sys
import time

APP = 'org.ziranlang.gliding'


def main(serial, apk):
    def adb(*words):
        return subprocess.check_output(['adb', '-s', serial, *words], text=True)

    def seen():
        for _ in range(5):
            if 'dumped' in adb('shell', 'uiautomator', 'dump', '/sdcard/gliding.xml'):
                break
            time.sleep(1)
        else:
            raise AssertionError('the screen cannot be read')
        page = adb('shell', 'cat', '/sdcard/gliding.xml')
        log = re.search(r'"log: ([^"]*)"', page)
        name = re.search(r'"page: (\w+)"', page)
        assert log and name, page[:2000]
        return name[1], log[1].split()

    def swipe(start, end, duration):
        """Swipes up from START to END, in dp below the window's top."""
        adb('shell', 'input', 'swipe', '300', str(top + round(start * density)), '300',
            str(top + round(end * density)), str(duration))
        time.sleep(3)
        return seen()[1]

    def tap(x, y):
        adb('shell', 'input', 'tap', str(round(x * density)),
            str(top + round(y * density)))

    def keyboard():
        return 'mInputShown=true' in adb('shell', 'dumpsys', 'input_method')

    def lines():
        return seen()[1]

    def told(log):
        return [re.sub(r'[+-]?\d+$', '', part) for part in log if part != 'scroll']

    def place(log):
        return int(re.search(r'\d+$', log[-1])[0])

    def onward(name):
        adb('shell', 'input', 'tap', '300', str(top + round(60 * density)))
        time.sleep(1)
        assert seen() == (name, []), (name, seen())

    adb('install', '-r', apk)
    try:
        adb('shell', 'am', 'start', '-W', '-n', APP + '/com.ziran.app.ZxActivity')
        density = int(adb('shell', 'wm', 'density').split()[-1]) / 160
        time.sleep(4)
        bars = re.search(r'statusBars.*?frame=\[\d+,\d+\]\[\d+,(\d+)\]',
                         adb('shell', 'dumpsys', 'window'))
        top = int(bars[1]) if bars else round(24 * density)
        whole = ['drag', 'release', 'glide', 'rest']
        found = {}

        def check(name, log, right):
            found[name] = log
            print(name, ' '.join(log), flush=True)
            # Android turns pages with an animation that tells of itself too.
            order = ['drag', 'release', 'glide', 'glide', 'rest', 'rest']
            assert told(log) == (order if name == 'pages' else whole) and right, (name, log)

        log = swipe(420, 180, 100)
        check('plain', log, place(log) > 400 and log[0] == 'drag0')
        # The finger went up: its velocity is negative, the offset's positive.
        released = next(part for part in log if part.startswith('release'))
        glided = next(part for part in log if part.startswith('glide'))
        assert '-' in released and '+' in glided, log
        onward('pages')
        log = swipe(420, 220, 120)
        check('pages', log, place(log) == 420)
        # Android cuts an interval of 70 dp to whole pixels.
        rows = [round(int(70 * density) * i / density) for i in range(60)]
        onward('snap')
        log = swipe(420, 180, 100)
        check('snap', log, place(log) in rows[2:])
        onward('one')
        log = swipe(420, 330, 60)
        check('one', log, place(log) in rows[1:3])
        onward('places')
        log = swipe(420, 330, 100)
        check('places', log, place(log) in (299, 300, 899, 900))
        onward('inverted')
        log = swipe(180, 420, 100)
        check('inverted', log, place(log) > 400)
        onward('locked')
        assert swipe(420, 180, 100) == []
        # What a tap on a button does while a field has the keyboard.
        for name, pressed, shown in (('never', False, False), ('handled', True, True),
                                     ('always', True, True)):
            onward(name)
            tap(180, 110)
            time.sleep(1.5)
            assert keyboard(), name
            tap(180, 170)
            time.sleep(1)
            log = lines()
            print(name, log, 'keyboard' if keyboard() else 'no keyboard', flush=True)
            assert ('press' in log) == pressed and keyboard() == shown, name
            tap(180, 260)
            time.sleep(1)
            assert keyboard() == (name == 'always'), name
            if name == 'never':
                # The next tap reaches the button.
                tap(180, 170)
                time.sleep(1)
                assert 'press' in lines(), name
        onward('dismiss')
        tap(180, 110)
        time.sleep(1.5)
        assert keyboard()
        swipe(300, 200, 200)
        assert not keyboard(), 'a drag leaves the keyboard'
    finally:
        adb('uninstall', APP)
    print('PASS gliding: order of events, pages, snapping, mirrored and locked lists, taps and drags with the keyboard')


if __name__ == '__main__':
    main(*sys.argv[1:])
