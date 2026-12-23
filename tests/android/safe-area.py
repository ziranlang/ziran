"""The activity keeps its contents clear of the bars. A page that asks for the covered
part before, while or after that happens gets nothing, at each of 20 starts.

Run under the phone's lock: python3 tests/android/safe-area.py SERIAL APK PACKAGE [STARTS]
"""
import subprocess
import sys
import time

SERIAL, APK, PACKAGE = sys.argv[1:4]
STARTS = int(sys.argv[4]) if len(sys.argv) > 4 else 20


def adb(*words):
    return subprocess.run(['adb', '-s', SERIAL, *words], check=True, capture_output=True,
                          timeout=60, text=True).stdout


def lines():
    return [line for line in adb('logcat', '-d', '-v', 'raw').splitlines()
            if line.split(' ')[0] in ('before', 'draw', 'header', 'ready')]


adb('install', '-r', '-t', APK)
wrong = []
try:
    for start in range(STARTS):
        adb('shell', 'am', 'force-stop', PACKAGE)
        adb('logcat', '-c')
        adb('shell', 'am', 'start', '-n', PACKAGE + '/com.ziran.app.ZxActivity')
        end = time.time() + 30
        while 'ready' not in lines():
            assert time.time() < end, 'the page did not start'
            time.sleep(0.3)
        said = lines()
        if any(line not in ('before 0', 'draw 0 0', 'header 0', 'ready') for line in said):
            wrong.append((start, said))
finally:
    adb('uninstall', PACKAGE)
assert not wrong, wrong
print(f'PASS nothing covers the page at {STARTS} starts')
