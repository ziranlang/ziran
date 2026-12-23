"""Dates on a phone: dates.py build APK, then dates.py SERIAL APK.

The lines are those of tests/compiler/date_places on a computer without a language
library, but for the local zone, which is the phone's.
"""
import os
from pathlib import Path
import re
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
APP = 'org.ziranlang.dates.test'
PAGE = ROOT / 'tests/compiler/date_places/phone.tsx'
LOCAL = ('own F', 'own S', 'none ', 'en ', 'GB ', 'de ')


def build(apk):
    subprocess.run(['sh', 'android/build.sh', 'build', PAGE.relative_to(ROOT)], cwd=ROOT, check=True,
                   env={**os.environ, 'ZIRAN_ANDROID_PACKAGE': APP, 'ZIRAN_ANDROID_APK': apk})


def phone(serial, apk):
    def adb(*words):
        return subprocess.check_output(['adb', '-s', serial, *words], text=True, errors='replace')

    adb('install', '-r', apk)
    try:
        adb('logcat', '-c')
        adb('shell', 'am', 'start', '-n', f'{APP}/com.ziran.app.ZxActivity')
        lines = []
        for _ in range(60):
            log = adb('logcat', '-d', '-v', 'brief', 'Ziran:V', '*:S')
            lines = re.findall(r'(?m)^\S/Ziran\s*\(\s*\d+\): (.*?)\r?$', log)
            if 'ended' in lines:
                break
            time.sleep(0.5)
        print('\n'.join(lines))
        assert 'ended' in lines, 'the app did not reach its end'
        expected = subprocess.check_output(['node', PAGE.with_name('dates.mjs')], text=True).splitlines()
        # The zones, UTC, an unknown zone and an invalid date are the same everywhere.
        same = [line for line in expected if not line.startswith((*LOCAL, 'fr ', 'Intl '))]
        assert [line for line in lines if line in same] == same, set(same) - set(lines)
    finally:
        adb('uninstall', APP)
    print('PASS dates on a phone')


if __name__ == '__main__':
    build(sys.argv[2]) if sys.argv[1] == 'build' else phone(*sys.argv[1:])
