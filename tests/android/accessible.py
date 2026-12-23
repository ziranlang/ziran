#!/usr/bin/env python3
"""An accessible view is one element to Android's screen reader, named by its contents.

Usage: accessible.py SERIAL APK, with APK built from accessible.tsx for
org.ziranlang.accessible. The app is removed afterwards.
"""
import re
import subprocess
import sys
import time

APP = 'org.ziranlang.accessible'


def main(serial, apk):
    def adb(*words):
        return subprocess.check_output(['adb', '-s', serial, *words], text=True)

    adb('install', '-r', apk)
    try:
        adb('shell', 'am', 'start', '-W', '-n', APP + '/com.ziran.app.ZxActivity')
        time.sleep(3)
        adb('shell', 'uiautomator', 'dump', '/sdcard/ziran-accessible.xml')
        tree = adb('shell', 'cat', '/sdcard/ziran-accessible.xml')
        adb('shell', 'rm', '/sdcard/ziran-accessible.xml')
        names = [name for name in re.findall(r'content-desc="([^"]*)"', tree) if name]
        # A value stands for the contents. The window's title comes first.
        assert names == ['Accessible', 'Monday 12 degrees', 'Own name', 'Half',
                         'Loading, busy', 'Alone', 'Name'], names
        busy = re.search(r'<node[^>]*content-desc="Loading, busy"[^>]*>', tree)[0]
        assert 'focusable="true"' in busy, busy
    finally:
        adb('uninstall', APP)
    print('PASS accessible views: one element each, with name, value and busy')


if __name__ == '__main__':
    main(*sys.argv[1:])
