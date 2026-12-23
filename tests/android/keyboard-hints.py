#!/usr/bin/env python3
"""Android's keyboard gets the hints that a field of React Native asks for.

Usage: keyboard-hints.py SERIAL APK, with APK built from keyboard-hints.tsx for
org.ziranlang.keyboardhints. The app is removed afterwards.
"""
import re
import subprocess
import sys
import time

APP = 'org.ziranlang.keyboardhints'
TEXT, NUMBER, PHONE = 1, 2, 3
CHARACTERS, WORDS, SENTENCES, CORRECT = 0x1000, 0x2000, 0x4000, 0x8000
LINES, PLAIN, URL, EMAIL = 0x20000, 0x80000, 0x10, 0x20
NONE, GO, SEARCH, SEND, NEXT, DONE = 1, 2, 3, 4, 5, 6
# As in React Native: sentences and Done unless the field says something else.
FIELDS = [(TEXT | SENTENCES, DONE), (TEXT | PLAIN, GO), (TEXT | WORDS | CORRECT, NEXT),
          (TEXT | CHARACTERS, SEARCH), (TEXT | EMAIL, DONE), (PHONE, DONE),
          (TEXT | URL | SENTENCES, SEND), (NUMBER, DONE),
          (TEXT | LINES | SENTENCES, None), (TEXT | SENTENCES, DONE)]


def main(serial, apk):
    def adb(*words):
        return subprocess.check_output(['adb', '-s', serial, *words], text=True)

    adb('install', '-r', apk)
    try:
        adb('shell', 'am', 'start', '-W', '-n', APP + '/com.ziran.app.ZxActivity')
        density = int(adb('shell', 'wm', 'density').split()[-1]) / 160
        time.sleep(3)
        bars = re.search(r'statusBars.*?frame=\[\d+,\d+\]\[\d+,(\d+)\]',
                         adb('shell', 'dumpsys', 'window'))
        top = int(bars[1]) if bars else round(24 * density)
        for i, (kind, action) in enumerate(FIELDS):
            adb('shell', 'input', 'tap', '200', str(top + round((30 * i + 15) * density)))
            time.sleep(1.2)
            state = adb('shell', 'dumpsys', 'input_method')
            found = re.findall(r'inputType=0x([0-9a-f]+) imeOptions=0x([0-9a-f]+)', state)
            assert found, 'no field has the focus'
            got = int(found[-1][0], 16), int(found[-1][1], 16) & 0xff
            shown = 'mInputShown=true' in state
            assert got[0] == kind and action in (None, got[1]), (
                i, hex(kind), action, hex(got[0]), got[1])
            assert shown == (i != 9), (i, shown)
    finally:
        adb('uninstall', APP)
    print('PASS keyboard hints: kind, capitals, correction, return key, no keyboard')


if __name__ == '__main__':
    main(*sys.argv[1:])
