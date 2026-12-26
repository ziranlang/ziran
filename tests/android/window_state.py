#!/usr/bin/env python3
"""An app hears of Home while Android pauses it, and what it saves then is there again.

Run under the phone's lock: python3 tests/android/window_state.py SERIAL APK
APK is tests/android/window_state.tsx. The app is removed at the end.
"""
import re
import subprocess
import sys
import time

from pages import package_of

SERIAL, APK = sys.argv[1:3]
PACKAGE = package_of(APK)


def shell(command):
    return subprocess.run(['adb', '-s', SERIAL, 'shell', command], check=True, capture_output=True,
                          timeout=60, text=True).stdout


def lines():
    return re.findall(r'window-\S.*', shell(f'logcat -d -T {since} -v raw --pid={pid} -e window-'))


def wait(text, seconds=20, times=1):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        found = [line.strip() for line in lines()]
        if sum(line.startswith(text) for line in found) >= times:
            return found
        time.sleep(0.3)
    raise AssertionError(f'no {text!r} in {lines()}')


def start():
    global since, pid
    # The process can survive task removal. Isolate each launch without clearing device logs.
    since = shell('date +%s.%3N').strip()
    shell(f'monkey -p {PACKAGE} -c android.intent.category.LAUNCHER 1')
    end = time.monotonic() + 10
    while not (process := shell(f'pidof {PACKAGE} || true').strip()):
        if time.monotonic() >= end:
            raise AssertionError(f'{PACKAGE} did not start')
        time.sleep(0.2)
    pid = int(process)
    saved = [line for line in wait('window-saved') if line.startswith('window-saved')][0]
    wait('window-state active active', 5)
    time.sleep(2)
    return saved


def check_writes(saved, cycles):
    parts = saved.removeprefix('window-saved ').split('|')
    assert len(parts) == 2, saved
    for part in parts:
        states = [word for word in part.split() if word in ('active', 'background')]
        assert states == ['active', 'background'] * cycles, saved


def press(name):
    tree = shell('uiautomator dump /sdcard/window-state.xml >/dev/null; cat /sdcard/window-state.xml;'
                 ' rm /sdcard/window-state.xml')
    left, top, right, bottom = map(int, re.search(
        rf'text="{name}"[^>]*bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', tree).groups())
    shell(f'input tap {(left + right) // 2} {(top + bottom) // 2}')


if shell(f'pm list packages {PACKAGE}').strip():
    raise SystemExit(f'{PACKAGE} is installed already; it stays as it is')
subprocess.run(['adb', '-s', SERIAL, 'install', '-t', APK], check=True, capture_output=True, timeout=120)
try:
    print('first', start())
    shell('input keyevent KEYCODE_HOME')
    print('home', wait('window-state background background', 5))
    time.sleep(1)
    print('back', [shell(f'monkey -p {PACKAGE} -c android.intent.category.LAUNCHER 1') and '',
                   *wait('window-state active active', 5, 2)][1:])
    time.sleep(1)
    order = [line.split()[1] for line in lines() if line.startswith('window-state')]
    print('order', order)
    # As window_order.tsx logs it with stock React Native; "active" comes once after the start.
    assert order == ['active', 'background', 'blur', 'active', 'focus'], order

    # Ended as soon as Android has paused it: both writes of the handler are there.
    shell(f'input keyevent KEYCODE_HOME; while dumpsys activity activities | grep -q "mResumedActivity.*{PACKAGE}";'
          f' do :; done; am force-stop {PACKAGE}')
    saved = start()
    print('ended', saved)
    check_writes(saved, 2)

    # Removed from the recent apps right after Home: the same.
    stack = re.search(rf'Stack id=(\d+)[^\n]*\n(?:(?!Stack id)[^\n]*\n)*?[^\n]*{re.escape(PACKAGE)}/',
                      shell('am stack list')).group(1)
    shell(f'input keyevent KEYCODE_HOME; while dumpsys activity activities | grep -q "mResumedActivity.*{PACKAGE}";'
          f' do :; done; am stack remove {stack}')
    time.sleep(1)
    assert PACKAGE not in shell('am stack list'), 'the task is still there'
    print('removed, process', shell(f'pidof {PACKAGE} || true').strip() or 'ended')
    saved = start()
    print('saved', saved)
    # The preceding launch saved two cycles. A stale value also ends in background.
    check_writes(saved, 1)

    # A listener that takes eight seconds doesn't hold up Android.
    press('slow')
    wait('window-slow')
    begin = time.monotonic()
    shell('input keyevent KEYCODE_HOME')
    while True:
        resumed = shell('dumpsys activity activities | grep mResumedActivity')
        elapsed = time.monotonic() - begin
        assert elapsed < 6, f'the pause took {elapsed:.1f} s'
        if PACKAGE not in resumed:
            break
    print(f'slow listener: away after {elapsed:.1f} s')
    wait('window-slow-done', 12)
    assert 'ANR in ' + PACKAGE not in shell(f'logcat -d -T {since} -e ANR'), 'Android called the app hanging'
    assert int(shell(f'pidof {PACKAGE}')) == pid, 'the app restarted'
finally:
    try:
        shell(f'am force-stop {PACKAGE}')
    finally:
        subprocess.run(['adb', '-s', SERIAL, 'uninstall', PACKAGE], check=True, timeout=60)
        assert not shell(f'pm list packages {PACKAGE}').strip(), 'test app still installed'
print('PASS window state')
