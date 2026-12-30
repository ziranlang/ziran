#!/usr/bin/env python3
"""own.py APK: compare what this module says of a phone with what Android says.

APK is own.tsx for org.ziran.rnown. ANDROID_SERIAL names the phone, which must be awake
and unlocked. The answers go to own.json, which run.ts reads. The app is removed at the
end.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

APP = 'org.ziran.rnown'
HERE = Path(__file__).resolve().parent
MODULE = HERE.parents[3] / 'modules/react'
SOURCES = ['native_platform.h', 'native_status.h']
adb = ['adb', '-s', os.environ['ANDROID_SERIAL']]


def shell(*command):
    return subprocess.run([*adb, 'shell', *command], capture_output=True, text=True,
                          timeout=60, check=True).stdout


def main(apk):
    subprocess.run([*adb, 'install', '-r', apk], check=True, timeout=180)
    try:
        subprocess.run([*adb, 'logcat', '-c'], check=True, timeout=30)
        shell('am', 'start', '-W', '-n', APP + '/com.ziran.app.ZxActivity')
        end = time.monotonic() + 40
        found = None
        while not found and time.monotonic() < end:
            time.sleep(1)
            log = subprocess.run([*adb, 'logcat', '-d', '-v', 'raw'], capture_output=True,
                                 text=True, errors='replace', timeout=30).stdout
            found = re.search(r'answers (\[.*\])', log)
        assert found, 'the app gave no answers'
        bars = shell('dumpsys', 'window', 'displays') + shell('dumpsys', 'window', 'windows')
        bar = (re.search(r'type=(?:ITYPE_STATUS_BAR|statusBars)[ ,]*frame=\[0,0\]\[\d+,(\d+)\]', bars)
               or re.search(r'Window #\d+ Window\{\w+ u0 StatusBar\}:.*?'
                            r' mFrame=\[0,0\]\[\d+,(\d+)\]', bars, re.S))
        assert bar, 'Android names no status bar'
        density = int(shell('wm', 'density').split()[-1]) / 160
        wanted = ['android', int(shell('getprop', 'ro.build.version.sdk')), int(bar[1]) / density]
    finally:
        subprocess.run([*adb, 'uninstall', APP], stdout=subprocess.DEVNULL, timeout=60)
    result = {
        'phone': shell('getprop', 'ro.product.model').strip(),
        'sources': hashlib.sha256(b''.join((MODULE / name).read_bytes()
                                           for name in SOURCES)).hexdigest(),
        'names': ['Platform.OS', 'Platform.Version', 'StatusBar.currentHeight'],
        'wanted': wanted,
        'answers': json.loads(found[1])}
    (HERE / 'own.json').write_text(json.dumps(result, indent=1) + '\n')
    print(result)


main(*sys.argv[1:])
