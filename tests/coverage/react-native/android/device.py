#!/usr/bin/env python3
"""device.py SERIAL: run the element cases in stock React Native on a phone.

Compares the answers with expected.json, which reference/fabric.cjs produced, and
writes the differences with the version, density and screen to device.json. At a
fractional density Android rounds places and sizes to whole pixels.
Build the app first with stock.sh. The phone must be awake and unlocked. Its
density is put back and the app removed at the end.
"""
import json
from pathlib import Path
import re
import subprocess
import sys
import time

if len(sys.argv) != 2:
    raise SystemExit('usage: device.py SERIAL')
root = Path(__file__).resolve().parents[4]
base = root / 'build/rn-android'
adb = ['adb', '-s', sys.argv[1]]


def shell(*command, check=True):
    return subprocess.run(adb + ['shell', *command], capture_output=True, text=True,
                          timeout=60, check=check).stdout


def answers(density):
    """The host line and the cases of one run at DENSITY dots per inch."""
    shell('am', 'force-stop', 'org.ziran.elementcases')
    shell('wm', 'density', str(density))
    subprocess.run(adb + ['logcat', '-c'], check=True, timeout=30)
    shell('am', 'start', '-n', 'org.ziran.elementcases/com.helloworld.MainActivity')
    end = time.monotonic() + 120
    while time.monotonic() < end:
        log = subprocess.run(adb + ['logcat', '-d', '-v', 'raw', '-s', 'ReactNativeJS'],
                             capture_output=True, text=True, timeout=30).stdout.splitlines()
        if 'complete' in log:
            host = next(line for line in log if line.startswith("'host'"))
            cases = [json.loads(line[5:]) for line in log if line.startswith('case ')]
            return json.loads(re.search(r'{.*}', host)[0]), dict(cases)
        time.sleep(1)
    raise SystemExit('The app gave no answers:\n' + subprocess.run(
        adb + ['logcat', '-d', '-t', '60'], capture_output=True, text=True).stdout)


before = re.search(r'Override density: (\d+)', shell('wm', 'density'))
apk = base / 'android/app/build/outputs/apk/release/app-release.apk'
subprocess.run(adb + ['install', '-r', str(apk)], check=True, timeout=120)
try:
    runs = [dict(zip(('host', 'cases'), answers(density))) for density in (320, 440)]
finally:
    shell('wm', 'density', before[1] if before else 'reset')
    subprocess.run(adb + ['uninstall', 'org.ziran.elementcases'], check=True, timeout=60)

cases = json.loads((root / 'tests/coverage/react-native/expected.json').read_text())['cases']
result = [{**run['host'], 'cases': len(run['cases']),
           'differences': {name: value for name, value in run['cases'].items()
                           if value != cases.get(name)}} for run in runs]
Path(__file__).with_name('device.json').write_text(
    json.dumps(result, indent=1, ensure_ascii=False) + '\n')
for run in result:
    print(f"density {run['density']}: {run['cases']} cases, {len(run['differences'])} differ")
