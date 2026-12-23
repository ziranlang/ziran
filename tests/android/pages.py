#!/usr/bin/env python3
"""Walk through an app on the attached phone and compare every page with a fresh drawing of it.

Usage: pages.py SERIAL APK OUTPUT [STEP...]

After each step the app goes to the background and back, so that Android asks for the whole
picture again. A page that rested and then differs had a part that wasn't painted after a
change. Such a page is kept twice, as NAME.png and NAME-fresh.png. A wrong value inside the
app looks the same both times and isn't found, so look at the pictures too.

A step is the start of a control's name, or back, up (a swipe), home (no comparison),
at:X,Y in pixels, wait:SECONDS or log:TEXT, which TEXT has to be in the app's log. Android
names no controls while a page moves without a pause; at: works there too. Without steps the first
twelve named controls are pressed, except those that send, buy or delete something.
Hold the phone's lock. An app that is installed already is left alone.
"""
import io
import os
from pathlib import Path
import re
import subprocess
import sys
import time
import xml.etree.ElementTree as ET

from PIL import Image, ImageChops

TREE = '/data/local/tmp/ziran-pages.xml'
AVOID = re.compile(r'delete|remove|share|send|buy|pay|donat|install|download|sign|account|call|reset|erase|'
                   r'print|wallpaper|import|upload|link|move', re.I)
BARS = 56, 90  # Android's own bars above and below the app, in pixels


class Phone:
    def __init__(self, serial, package, output):
        sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
        self.adb, self.package, self.output = [str(sdk / 'platform-tools/adb'), '-s', serial], package, output

    def run(self, *command):
        return subprocess.run(self.adb + list(command), capture_output=True, timeout=300).stdout

    def shell(self, command):
        return self.run('shell', command).decode(errors='replace').strip()

    def picture(self):
        return Image.open(io.BytesIO(self.run('exec-out', 'screencap', '-p'))).convert('RGB')

    def open(self):
        self.shell(f'monkey -p {self.package} -c android.intent.category.LAUNCHER 1')

    def controls(self):
        """Name and middle of everything that can be pressed, from top to bottom."""
        text = self.shell(f'rm -f {TREE}; uiautomator dump {TREE} >/dev/null 2>&1; cat {TREE}; rm -f {TREE}')
        found = []
        for node in ET.fromstring(text).iter('node') if text.startswith('<?xml') else ():
            left, top, right, bottom = map(int, re.findall(r'\d+', node.get('bounds', '')) or (0,) * 4)
            name = (node.get('text') or node.get('content-desc') or '').strip()
            if name and node.get('clickable') == 'true' and node.get('package') == self.package and right > left \
                    and bottom > BARS[0]:
                found.append((name, (left + right) // 2, (max(top, BARS[0]) + bottom) // 2))
        return found

    def press(self, start):
        for _ in range(4):
            controls = self.controls()
            for name, x, y in controls:
                if name.startswith(start):
                    self.shell(f'input tap {x} {y}')
                    return
            time.sleep(1)
        raise SystemExit(f'nothing to press is called {start!r}: {[name for name, _, _ in controls][:40]}')

    def compare(self, name):
        """The number of pixels that a fresh drawing changes, or None while the page moves."""
        time.sleep(1.5)
        before = self.picture()
        time.sleep(.7)
        rest = self.picture()
        rest.save(self.output / f'{name}.png')
        box = (0, BARS[0], rest.width, rest.height - BARS[1])
        self.shell('input keyevent KEYCODE_HOME')
        time.sleep(1.5)
        self.open()
        time.sleep(2.5)
        fresh = self.picture()
        if ImageChops.difference(before.crop(box), rest.crop(box)).getbbox():
            return None
        changed = ImageChops.difference(rest.crop(box), fresh.crop(box)).convert('L').point(lambda v: 255 * (v > 24))
        count = changed.histogram()[255]
        if count:
            fresh.save(self.output / f'{name}-fresh.png')
        return count


def package_of(apk):
    tools = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk')) / 'build-tools'
    newest = max(tools.iterdir(), key=lambda path: [int(part) for part in re.findall(r'\d+', path.name)])
    badging = subprocess.check_output([str(newest / 'aapt2'), 'dump', 'badging', apk], text=True)
    return re.match(r"package: name='([^']+)'", badging)[1]


def main(serial, apk, output, *steps):
    output = Path(output)
    output.mkdir(parents=True, exist_ok=True)
    phone = Phone(serial, package_of(apk), output)
    if phone.shell(f'pm path {phone.package}'):
        raise SystemExit(f'{phone.package} is installed already; it stays as it is')
    wrong = []

    def page(name, step):
        time.sleep(1)
        if phone.shell(f'pidof {phone.package}') != process:
            print(f'{name} {step}: the app has ended', flush=True)
            return
        count = phone.compare(name)
        print(f'{name} {step}: ' + ('moves, not compared' if count is None else f'{count} pixels differ'), flush=True)
        if count:
            wrong.append(f'{name} was not painted completely')

    try:
        if b'Success' not in phone.run('install', '-r', '-g', apk):
            raise SystemExit('the app cannot be installed')
        seed = os.environ.get('PAGES_SEED')  # a command that fills the new app, with its package as last word
        if seed:
            subprocess.run([*seed.split(), phone.package], check=True)
        phone.shell('logcat -c; input keyevent KEYCODE_WAKEUP')
        phone.open()
        time.sleep(12)
        process = phone.shell(f'pidof {phone.package}')
        page('00', 'start')
        pressed = set()
        for number in range(1, len(steps) + 1 if steps else 13):
            step = steps[number - 1] if steps else next(
                (name for name, _, _ in phone.controls() if name not in pressed and not AVOID.search(name)), None)
            if step is None:
                break
            pressed.add(step)
            kind, _, value = step.partition(':')
            if kind == 'wait' and value:
                time.sleep(float(value))
            elif kind == 'log' and value:
                log = phone.shell(f'logcat -d --pid={process}')
                found = [line for line in log.splitlines() if value in line]
                print('log:', found[0] if found else f'{value!r} is missing')
                wrong += [] if found else [f'no {value!r} in the log']
                continue
            elif step in ('back', 'home'):
                phone.shell('input keyevent KEYCODE_' + step.upper())
            elif step == 'up':
                phone.shell('input swipe 360 1100 360 500 200')
                time.sleep(2)
            elif kind == 'at' and value:
                phone.shell('input tap ' + value.replace(',', ' '))
            else:
                phone.press(step)
            if step != 'home':
                page(f'{number:02d}', step)
        log = phone.shell(f'logcat -d --pid={process}')
        (output / 'log.txt').write_text(log)
        if phone.shell(f'pidof {phone.package}') != process:
            wrong.append('the app did not keep running')
        crash = phone.shell('logcat -d -b crash')
        if phone.package in crash:
            wrong.append('crash log:\n' + crash[-3000:])
        print('from the program:', '\n'.join(line for line in log.splitlines() if ' Ziran' in line)[-2000:] or 'nothing')
    finally:
        phone.shell(f'am force-stop {phone.package}')
        phone.run('uninstall', phone.package)
    if wrong:
        raise SystemExit('FAIL ' + '\n'.join(wrong))
    print('PASS pages')


if __name__ == '__main__':
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
