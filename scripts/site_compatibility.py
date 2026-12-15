"""Supply export checks and platform inventories to the coverage card renderer."""

import json
from pathlib import Path
import subprocess
import sys


COVERAGE = Path(__file__).resolve().parents[1] / 'tests/coverage'
COMPATIBILITY = COVERAGE / 'compatibility'


def export_reports():
    entries = json.loads((COMPATIBILITY / 'exports.json').read_text())
    for name, title in [('react-native', 'React Native'), ('react-dom', 'React DOM')]:
        report, = json.loads(subprocess.check_output(
            [sys.executable, COMPATIBILITY / 'run.py', name, '--json']))
        report['entries'] = [entry for entry in entries if entry['name'].split('/')[0] == name]
        yield name, title, report


def platform_inventories():
    android = json.loads((COVERAGE / 'android/pin.json').read_text())
    level, revision = android['api_level'], android['platform_revision']
    sdk = (f'API {level} r{revision} (ZIP)',
           f'https://dl.google.com/android/repository/platform-{level}_r{revision:02}.zip')
    yield 'android', 'Android', sum(android['reference'].values()), 'Java APIs', sdk
    for name, label, scope in [('android-ndk', 'Android NDK', 'Native C APIs'),
                               ('linux', 'Linux', 'Syscall ABIs'),
                               ('windows', 'Windows', 'Win32 APIs')]:
        pin = json.loads((COMPATIBILITY / f'{name}.json').read_text())
        version = pin['version']
        if name == 'android-ndk':
            # Android publishes NDK releases by letter, the inventory records the build ID.
            release = {'28.2.13676358': 'r28c'}[version.split()[0]]
            reference = (f"{release} · {version.split(' ', 1)[1]}",
                         f'https://github.com/android/ndk/releases/tag/{release}')
        elif name == 'linux':
            reference = (f'UAPI {version}',
                         f'https://github.com/gregkh/linux/tree/v{version}/arch/x86/entry/syscalls')
        else:
            reference = (f'MinGW-w64 {version}',
                         f'https://github.com/mingw-w64/mingw-w64/tree/v{version}/mingw-w64-crt')
        yield name, label, pin['total'], scope, reference
