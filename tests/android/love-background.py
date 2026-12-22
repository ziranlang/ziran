#!/usr/bin/env python3
"""love-background.py SERIAL: a LÖVE game waits while another app covers it.

Builds love-background.lua, installs it as org.ziranlang.test.background on
the given emulator or test device and removes it again.
"""
from pathlib import Path
import os
import re
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
PACKAGE = 'org.ziranlang.test.background'
LINK = '''            <intent-filter>
                <action android:name="android.intent.action.VIEW" />
                <category android:name="android.intent.category.DEFAULT" />
                <data android:scheme="zxbackground" />
            </intent-filter>
        </activity>'''


def adb(*args):
    return subprocess.run(['adb', '-s', sys.argv[1], *args], text=True, timeout=90,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout.strip()


def build(folder):
    (folder / 'ziran.toml').touch()
    (folder / 'main.lua').write_text((ROOT / 'tests/android/love-background.lua').read_text())
    manifest = (ROOT / 'android/LoveManifest.xml').read_text()
    manifest = manifest.replace('org.ziranlang.app', PACKAGE).replace('        </activity>', LINK)
    manifest = manifest.replace('android:resizeableActivity', 'android:launchMode="singleTask" android:resizeableActivity')
    (folder / 'AndroidManifest.xml').write_text(manifest)
    abi = adb('shell', 'getprop', 'ro.product.cpu.abi')
    subprocess.run(['sh', 'android/build.sh', 'build', folder / 'main.lua'], cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                   env={**os.environ, 'ZIRAN_ANDROID_ABIS': abi, 'ZIRAN_ANDROID_PACKAGE': PACKAGE,
                        'ZIRAN_ANDROID_MANIFEST': str(folder / 'AndroidManifest.xml'),
                        'ZIRAN_ANDROID_APK': str(folder / 'test.apk')})
    return folder / 'test.apk'


def pid():
    return adb('shell', 'pidof', PACKAGE)


def ticks():
    fields = adb('shell', 'cat', f'/proc/{pid()}/stat').rsplit(')', 1)[1].split()
    return int(fields[11]) + int(fields[12])


def lines():
    return re.findall(r'BG (.*)', adb('logcat', '-d', '-s', 'love:I'))


def wait(found, message):
    end = time.monotonic() + 30
    while time.monotonic() < end:
        if found(lines()):
            return
        time.sleep(0.5)
    raise AssertionError(message + ': ' + repr(lines()[-8:]))


def front():
    adb('shell', 'am', 'start', '-n', PACKAGE + '/com.ziran.app.LoveActivity')


def home():
    before = lines().count('visible false music true tone false')
    adb('shell', 'input', 'keyevent', 'KEYCODE_HOME')
    wait(lambda log: log.count('visible false music true tone false') > before, 'the game was not told')


def main():
    if f'package:{PACKAGE}' in adb('shell', 'pm', 'list', 'packages', PACKAGE).splitlines():
        raise SystemExit(f'{PACKAGE} is already installed')
    with tempfile.TemporaryDirectory() as folder:
        apk = build(Path(folder))
        if 'Success' not in adb('install', str(apk)):
            raise SystemExit('could not install the test game')
    try:
        adb('logcat', '-c')
        front()
        wait(lambda log: sum(x.startswith('frames') for x in log) > 2, 'the game did not start')
        process = pid()

        home()
        time.sleep(3)
        start = ticks()
        time.sleep(20)
        used = ticks() - start
        assert used <= 20, f'{used} of 2000 ticks used in the background'

        adb('logcat', '-c')
        for _ in range(5):
            front()
            wait(lambda log: log and log[-1].startswith('frames'), 'the game did not go on')
            home()
            time.sleep(1)
        assert pid() == process, 'the game was restarted'
        longest = max(float(x) for x in re.findall(r'longest ([\d.]+)', '\n'.join(lines())))
        assert longest < 0.9, f'a step of {longest} s contains the pause'

        adb('logcat', '-c')
        adb('shell', 'am', 'start', '-a', 'android.intent.action.VIEW', '-d', 'zxbackground://hello')
        wait(lambda log: any(x.startswith('url zxbackground://hello') for x in log), 'the link was lost')
        wait(lambda log: log[-1].startswith('frames') and log[-1].endswith('music true tone false'),
             'the music did not go on')
    finally:
        adb('uninstall', PACKAGE)
    print(f'A covered game waits ({used} of 2000 ticks), returns five times and gets its link')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    main()
