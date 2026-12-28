"""Compare grouping, search and preset iteration against the real Sleep sources.

Run python3 -B tests/compiler/kotlin_sleep_settings.py ../../kryon/sleep.
Use --jvm for the standalone Kotlin reference.
"""

import argparse
from pathlib import Path
import tempfile

from kotlin_package import CASES, check
from kotlin_sleep import run_jvm


EXPECTED = '''[]
Sleep schedule
GOAL
BEDTIME
Sleep log
FILES
BACKUPS
Health & tracking
HEALTH
AUTO
LUCID
Connected devices
HEART
HUE
EVENTS
[diary]
Sleep log
FILES
BACKUPS
[DEVICES pulse]
Connected devices
HEART
[no matches]
Connected devices
HUE|HEART|HUE
Health & tracking
AUTO|HEALTH
Sleep schedule
GOAL
6
Drizzle/true
Coast/true
Storm/true
7
8
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    parser.add_argument('--jvm', action='store_true')
    args = parser.parse_args()
    package = args.sleep.resolve() / 'src/main/java/xyz/waozi/sleep'
    source = CASES / 'sleep/GroupedSettings.kt'
    dependencies = [package / 'SettingSection.kt', package / 'NatureMix.kt']
    with tempfile.TemporaryDirectory(prefix='sleep-settings-') as directory:
        scratch = Path(directory)
        reference = scratch / 'reference.txt'
        with reference.open('wb') as out:
            run_jvm(source, scratch, out, *dependencies)
        actual = reference.read_text()
        if actual != EXPECTED:
            raise ValueError(f'Unexpected Kotlin/JVM settings groups and presets\n{actual}')
        print('Kotlin/JVM passed search, group order, selector count and preset destructuring')
        if not args.jvm:
            check([source, *dependencies], expected=actual)


if __name__ == '__main__':
    main()
