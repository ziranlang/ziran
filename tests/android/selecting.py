#!/usr/bin/env python3
"""A long press selects text as React Native 0.88 does on Android 9.

Usage: selecting.py SERIAL APK, with APK built from selecting.tsx for
org.ziranlang.selecting. Every expected text is what the same page gave when stock React
Native ran it on the same phone. The app is removed afterwards. It uses the clipboard.
"""
import io
import re
import subprocess
import sys
import time

from PIL import Image

APP = 'org.ziranlang.selecting'
HANDLE, MENU = (128, 203, 196), (66, 66, 66)
LINE = 'beta gamma delta epsilon zeta eta theta iota kappa'


def areas(picture, color, top, least):
    """The boxes of the areas in one color, read at every fourth pixel."""
    (width, height), pixel, seen, found = picture.size, picture.load(), set(), []
    height -= 90

    def matches(point):
        return (0 <= point[0] < width and top <= point[1] < height and point not in seen
                and all(abs(a - b) < 14 for a, b in zip(pixel[point], color)))

    for start in ((x, y) for y in range(top, height, 4) for x in range(0, width, 4)):
        if not matches(start):
            continue
        seen.add(start)
        area, open_points = [], [start]
        while open_points:
            x, y = open_points.pop()
            area.append((x, y))
            for point in ((x + 4, y), (x - 4, y), (x, y + 4), (x, y - 4)):
                if matches(point):
                    seen.add(point)
                    open_points.append(point)
        if len(area) >= least:
            xs, ys = zip(*area)
            found.append((min(xs), min(ys), max(xs), max(ys)))
    return sorted(found, key=lambda box: (box[1] // 20, box[0]))


class Phone:
    def __init__(self, serial):
        self.serial = serial

    def raw(self, *words):
        return subprocess.check_output(['adb', '-s', self.serial, *map(str, words)])

    def shell(self, *words, wait=0.0):
        text = self.raw('shell', *words).decode()
        time.sleep(wait)
        return text

    def measure(self):
        self.density = int(self.shell('wm', 'density').split()[-1]) / 160
        self.top = int(re.search(r'text="log:[^>]*bounds="\[\d+,(\d+)\]', self.page())[1])

    def page(self):
        self.shell('rm', '-f', '/sdcard/selecting.xml')
        for _ in range(8):
            if 'dumped' in self.shell('uiautomator', 'dump', '/sdcard/selecting.xml'):
                return self.shell('cat', '/sdcard/selecting.xml')
            time.sleep(1)
        raise AssertionError('no view of the page')

    def log(self):
        return re.search(r'text="log:([^"]*)"', self.page())[1]

    def at(self, x, y):
        return round(x * self.density), self.top + round(y * self.density)

    def swipe(self, start, end, milliseconds):
        self.shell('input', 'swipe', *start, *end, milliseconds, wait=1)

    def hold(self, x, y):
        self.swipe(self.at(x, y), self.at(x, y), 900)

    def tap(self, x, y):
        self.shell('input', 'tap', *self.at(x, y), wait=0.8)

    def look(self):
        """The handles and the menu that show."""
        picture = Image.open(io.BytesIO(self.raw('exec-out', 'screencap', '-p'))).convert('RGB')
        menus = areas(picture, MENU, self.top, 300)
        return areas(picture, HANDLE, self.top, 30), menus[0] if menus else None

    def drag(self, handle, dx, dy):
        x, y = (handle[0] + handle[2]) // 2, (handle[1] + handle[3]) // 2
        self.swipe((x, y), (x + round(dx * self.density), y + round(dy * self.density)), 700)

    def copied(self):
        """Copies with the menu, pastes into the field, reads it and empties it."""
        menu = self.look()[1]
        assert menu, 'no menu'
        self.shell('input', 'tap', menu[0] + 45, (menu[1] + menu[3]) // 2, wait=0.8)
        self.tap(300, 55)
        self.shell('input', 'keyevent', 279, wait=0.8)
        text = re.search(r'text="([^"]*)"[^>]*class="android.widget.EditText"', self.page())[1]
        self.shell('input', 'keyevent', 123, *[67] * len(text))
        self.shell('input', 'keyevent', 4, wait=1.2)
        return text


def main(serial, apk):
    phone = Phone(serial)
    phone.raw('install', '-r', apk)
    try:
        phone.shell('am', 'start', '-n', APP + '/com.ziran.app.ZxActivity', wait=4)
        phone.measure()
        # Where to press, which handle to drag, how far, and what is then selected.
        for name, x, y, handle, dx, dy, expected in (
                ('a word further', 75, 125, 1, 60, 0, 'beta gamma'),
                ('less than a line down', 75, 125, 1, 30, 20, 'beta gamma'),
                ('a line down', 75, 125, 1, 30, 45, LINE),
                ('dropped on a space', 120, 125, 0, -70, 0, 'beta gamma'),
                ('out of a link', 80, 245, 1, 50, 0, 'link and'),
                ('into a link', 80, 245, 0, -60, 0, 'this link'),
                ('an accent', 50, 305, None, 0, 0, 'e\u0301tude'),
                ('a Thai word', 190, 305, None, 0, 0,
                 '\u0e41\u0e25\u0e19\u0e14\u0e4c'),
                ('a row of a list', 20, 365, None, 0, 0, 'second')):
            phone.hold(x, y)
            if handle is not None:
                phone.drag(phone.look()[0][handle], dx, dy)
            text = phone.copied()
            assert text == expected, (name, text, expected)
        phone.hold(75, 125)
        phone.tap(200, 400)
        handles, menu = phone.look()
        assert len(handles) == 2 and menu, ('a tap outside keeps it', handles, menu)
        phone.tap(30, 125)
        assert phone.look() == ([], None), 'a tap in the text ends it'
        phone.hold(60, 215)
        assert phone.look() == ([], None), 'onLongPress comes first'
        phone.hold(75, 125)
        before = phone.look()
        phone.swipe(phone.at(200, 400), phone.at(200, 340), 300)
        handles, menu = phone.look()
        assert len(handles) == 2 and menu and handles != before[0], 'it scrolls along'
        phone.swipe(phone.at(200, 340), phone.at(200, 400), 300)
        assert phone.look() == before, (before, phone.look())
        assert phone.log().split() == ['at0,0', 'long2', 'drag', 'drag'], phone.log()
        print('PASS words, handles, copy, taps and scrolling as in React Native')
    finally:
        phone.raw('uninstall', APP)


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
