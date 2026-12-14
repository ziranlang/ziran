"""Supply export checks and platform inventories to the coverage card renderer."""

import json
from pathlib import Path
import subprocess
import sys


COVERAGE = Path(__file__).resolve().parents[1] / 'tests/coverage'
COMPATIBILITY = COVERAGE / 'compatibility'


def export_reports():
    for name, title in [('react-native', 'React Native'), ('react-dom', 'React DOM')]:
        report, = json.loads(subprocess.check_output(
            [sys.executable, COMPATIBILITY / 'run.py', name, '--json']))
        yield name, title, report


def platform_inventories():
    android = json.loads((COVERAGE / 'android/pin.json').read_text())
    yield 'android', 'Android', sum(android['reference'].values()), f"Java APIs · API {android['api_level']}"
    for name, label, scope in [('android-ndk', 'Android NDK', 'Native C APIs'),
                               ('linux', 'Linux', 'Native APIs'),
                               ('windows', 'Windows', 'Win32 APIs')]:
        pin = json.loads((COMPATIBILITY / f'{name}.json').read_text())
        yield name, label, pin['total'], scope
