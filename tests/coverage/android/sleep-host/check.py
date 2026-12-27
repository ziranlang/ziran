"""Run python3 tests/coverage/android/sleep-host/check.py [sleep_checkout].

--print emits a candidate inventory for manual review. Only matching class
files are decoded. Wildcards use same-file lexical candidates, including
possible false positives. Neither imports nor jar matches verify behavior.
"""

import argparse
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import run as sdk


def intersection(root, jar):
    classes = {entry[:-6].replace('/', '.').replace('$', '.'): entry
               for entry in jar.namelist() if entry.startswith('android/') and entry.endswith('.class')}
    members = {}

    def match(name):
        owner, _, member = name.rpartition('.')
        key = name if name in classes else owner
        if key not in classes:
            return 'unmatched'
        if key not in members:
            entry = classes[key]
            flags, _, fields, methods = sdk.parse_class(jar.read(entry), entry)
            if not sdk.visible(flags):
                return 'unmatched'
            members[key] = {n.decode('ascii') for f, n, _ in fields + methods if sdk.visible(f)}
        if name == key:
            return 'type'
        return 'member' if member in members[key] else 'unmatched'

    rows = set()
    for path in (root / 'src/main').rglob('*.kt'):
        source = path.read_text()
        body = re.sub(r'^import .*$', '', source, flags=re.M)
        words = set(re.findall(r'\b[A-Z]\w*', body))
        for name in re.findall(r'\bandroid(?:\.[a-z]\w*)+\.[A-Z]\w*', body):
            rows.add(f'qualified-{match(name)} {name}')
        for name in re.findall(r'^import ((?:androidx?|com\.google|org\.json)\.[\w.*]+)', source, re.M):
            if not name.startswith('android.'):
                rows.add('external-import ' + name)
            elif name.endswith('.*'):
                rows.add('wildcard ' + name)
                for word in words:
                    candidate = name[:-1] + word
                    kind = match(candidate)
                    if kind != 'unmatched':
                        rows.add(f'candidate-{kind} {candidate}')
            else:
                rows.add(f'explicit-{match(name)} {name}')
    return rows


def inventory(root):
    pin = sdk.load_pin()
    path = sdk.resolve_jar(pin)
    if sdk.sha256_of(path) != pin['sha256']:
        raise SystemExit('Android SDK jar differs from pin.json')
    revision = subprocess.check_output(['git', '-C', root, 'rev-parse', 'HEAD'], text=True).strip()
    with ZipFile(path) as jar:
        rows = intersection(root, jar)
    manifest = ET.parse(root / 'src/main/AndroidManifest.xml')
    owners = {child: parent.get("{http://schemas.android.com/apk/res/android}name")
              for parent in manifest.findall("application/*") for child in parent.iter() if child is not parent}
    for node in manifest.iter():
        if node.tag in {'uses-permission', 'uses-feature', 'application', 'activity', 'activity-alias',
                        'receiver', 'service', 'property', 'package', 'action', 'category', 'meta-data'}:
            attrs = sorted((key.split('}')[-1], value) for key, value in node.attrib.items())
            if owners.get(node):
                attrs.append(("owner", owners[node]))
            rows.add(node.tag + ' ' + ' '.join(f'{k}={v}' for k, v in attrs))
    gradle = (root / 'build.gradle.kts').read_text()
    for line in gradle.splitlines():
        if line.strip().startswith(('implementation(', 'ksp(', 'for (module', 'compileSdk', 'minSdk', 'targetSdk')):
            rows.add('gradle ' + line.strip())
    return f"Sleep {revision}\n{pin['platform']} {pin['sha256']}\n" + '\n'.join(sorted(rows)) + '\n'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', nargs='?', type=Path, default=HERE.parents[5] / 'kryon/sleep')
    parser.add_argument('--print', action='store_true')
    args = parser.parse_args()
    actual = inventory(args.root)
    if args.print:
        print(actual, end='')
    elif actual != (HERE / 'inventory.txt').read_text():
        raise SystemExit('Sleep host inventory changed. Review --print against inventory.txt')
    else:
        print('Sleep imports and manifest match. No API behavior verified.')
