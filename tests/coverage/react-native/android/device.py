#!/usr/bin/env python3
"""Run the element cases in stock React Native on a private emulator.

Compares the answers with expected.json, which reference/fabric.cjs produced, and
writes the differences with the version, density and screen to device.json. At a
fractional density Android rounds places and sizes to whole pixels.
Build the app first with stock.sh. The emulator has its own port, ADB server and
data, and stops at the end.
"""
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import time

root = Path(__file__).resolve().parents[4]
base = root / 'build/rn-android'
sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
port = 5690
state = base / 'device'
state.mkdir(exist_ok=True)
env = {key: os.environ[key] for key in ('PATH', 'LANG', 'TMPDIR') if key in os.environ}
env.update(HOME=str(state), ANDROID_HOME=str(sdk), ANDROID_AVD_HOME=str(state),
           ANDROID_ADB_SERVER_PORT='5695')
adb = [str(sdk / 'platform-tools/adb'), '-s', f'emulator-{port}']


def shell(*command, check=True):
    return subprocess.run(adb + ['shell', *command], env=env, capture_output=True, text=True,
                          timeout=60, check=check).stdout


def answers(density):
    """The host line and the cases of one run at DENSITY dots per inch."""
    shell('am', 'force-stop', 'org.ziran.elementcases')
    shell('wm', 'density', str(density))
    subprocess.run(adb + ['logcat', '-c'], env=env, check=True, timeout=30)
    shell('am', 'start', '-n', 'org.ziran.elementcases/com.helloworld.MainActivity')
    end = time.monotonic() + 120
    while time.monotonic() < end:
        log = subprocess.run(adb + ['logcat', '-d', '-v', 'raw', '-s', 'ReactNativeJS'], env=env,
                             capture_output=True, text=True, timeout=30).stdout.splitlines()
        if 'complete' in log:
            host = next(line for line in log if line.startswith("'host'"))
            cases = [json.loads(line[5:]) for line in log if line.startswith('case ')]
            return json.loads(re.search(r'{.*}', host)[0]), dict(cases)
        time.sleep(1)
    raise SystemExit('The app gave no answers:\n' + subprocess.run(
        adb + ['logcat', '-d', '-t', '60'], env=env, capture_output=True, text=True).stdout)


if not (state / 'cases.ini').exists():
    subprocess.run([str(sdk / 'cmdline-tools/latest/bin/avdmanager'), 'create', 'avd', '-n', 'cases',
                    '-k', 'system-images;android-35;google_apis;x86_64', '-d', 'pixel_3a'],
                   input='no\n', text=True, env=env, check=True, capture_output=True)
with (state / 'emulator.log').open('wb') as log:
    emulator = subprocess.Popen(
        [str(sdk / 'emulator/emulator'), '@cases', '-port', str(port), '-no-window', '-no-audio',
         '-no-boot-anim', '-no-snapshot', '-gpu', 'swiftshader', '-cores', '3', '-memory', '1536'],
        env=env, stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
try:
    end = time.monotonic() + 300
    while shell('getprop', 'sys.boot_completed', check=False).strip() != '1':
        if emulator.poll() is not None or time.monotonic() > end:
            raise SystemExit(f'The emulator did not start; see {state}/emulator.log')
        time.sleep(2)
    time.sleep(15)
    apk = base / 'android/app/build/outputs/apk/release/app-release.apk'
    subprocess.run(adb + ['install', '-r', str(apk)], env=env, check=True, timeout=120)
    runs = [dict(zip(('host', 'cases'), answers(density))) for density in (320, 440)]
finally:
    os.killpg(emulator.pid, signal.SIGTERM)
    try:
        emulator.wait(timeout=20)
    except subprocess.TimeoutExpired:
        os.killpg(emulator.pid, signal.SIGKILL)
    subprocess.run([adb[0], 'kill-server'], env=env, timeout=20)

cases = json.loads((root / 'tests/coverage/react-native/expected.json').read_text())['cases']
result = [{**run['host'], 'cases': len(run['cases']),
           'differences': {name: value for name, value in run['cases'].items()
                           if value != cases.get(name)}} for run in runs]
Path(__file__).with_name('device.json').write_text(
    json.dumps(result, indent=1, ensure_ascii=False) + '\n')
for run in result:
    print(f"density {run['density']}: {run['cases']} cases, {len(run['differences'])} differ")
