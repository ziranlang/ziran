#!/usr/bin/env python3
"""The Java classes for languages use only what their Android version has.

Compiles them and looks up each method and field in the version table of the Android SDK.
Newer ones must stand here, with the version that the code asks for first.
"""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
JAVA = ROOT / 'android/java/com/ziran/app'
NAMES = ('ZxLocale', 'IcuLocale', 'IcuNumbers', 'IcuWords', 'JavaLocale', 'JavaNumbers',
         'NumberSkeleton', 'LocaleText', 'EnglishText', 'ShapedNumbers')
ASKED = {'AM_PM_MIDNIGHT_NOON': 28, 'FLEXIBLE_DAY_PERIOD': 28, 'CANONICAL_LOCATION': 28,
         'getMinusSignString': 28, 'getPlusSignString': 28, 'android/icu/text/ListFormatter': 33,
         'android/icu/text/RelativeDateTimeFormatter': 28}


def since(classes, name, member):
    entry = classes.get(name)
    if entry is None:
        return None
    versions = [int(m.get('since') or entry.get('since') or 1) for m in entry
                if m.tag in ('method', 'field') and m.get('name') == member]
    for parent in entry:
        if parent.tag in ('extends', 'implements'):
            versions.append(since(classes, parent.get('name'), member))
    return min((v for v in versions if v is not None), default=None)


def main():
    sdk = Path(os.environ.get('ANDROID_HOME') or Path.home() / 'Android/Sdk')
    platforms = sorted((sdk / 'platforms').glob('android-*/data/api-versions.xml'))
    if not platforms:
        raise SystemExit('api levels: the Android SDK is required')
    classes = {c.get('name'): c for c in ET.parse(platforms[-1]).getroot().iter('class')}
    with tempfile.TemporaryDirectory(prefix='api-levels-') as temp:
        subprocess.run(['javac', '-nowarn', '-source', '11', '-target', '11', '-Xlint:-options',
                        '-cp', platforms[-1].parents[1] / 'android.jar', '-d', temp,
                        *(JAVA / f'{name}.java' for name in NAMES)], check=True, stderr=subprocess.DEVNULL)
        files = sorted(Path(temp).rglob('*.class'))
        wrong = []
        for file in files:
            code = subprocess.check_output(['javap', '-c', '-p', file], text=True)
            lowest = 24 if file.name.startswith('Icu') else 21
            for owner, member, kind in re.findall(
                    r'(?:Method|Field) ((?:java|android)/[\w/$]+)\."?([<\w>]+)"?:(\S+)', code):
                version = since(classes, owner, member + (kind if kind.startswith('(') else ''))
                asked = max(ASKED.get(member, 0), ASKED.get(owner.split('$')[0], 0), lowest)
                if version is None or version > asked:
                    wrong.append(f'{file.name}: {owner}.{member} needs Android API {version}')
    assert files and not wrong, '\n'.join(sorted(set(wrong)))
    print(f'PASS {len(files)} classes')


if __name__ == '__main__':
    sys.exit(main())
