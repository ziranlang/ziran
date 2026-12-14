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
    yield 'android', 'Android SDK', sum(android['reference'].values())
    for name, label in [('android-ndk', 'Android NDK'), ('linux', 'Linux'), ('windows', 'Windows')]:
        pin = json.loads((COMPATIBILITY / f'{name}.json').read_text())
        yield name, label, pin['total']
