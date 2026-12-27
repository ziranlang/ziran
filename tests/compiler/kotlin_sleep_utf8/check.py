"""Run python3 -B tests/compiler/kotlin_sleep_utf8/check.py ../../kryon/sleep with a built SDK."""

import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from kotlin_uri import compare


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    rules = parser.parse_args().sleep.resolve() / 'src/main/java/xyz/waozi/sleep/AutomationRules.kt'
    compare(Path(__file__).with_name('Payload.kt').resolve(), rules)
