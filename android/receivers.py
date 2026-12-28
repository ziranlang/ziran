"""Generate Android component classes for checked ZX exports."""
import json
from pathlib import Path
import re
import subprocess
import sys
from xml.etree import ElementTree as ET

compiler, image, manifest, build, selected = sys.argv[1:6]
application = sys.argv[6] if len(sys.argv) > 6 else ''
services = sys.argv[7].split(',') if len(sys.argv) > 7 and sys.argv[7] else []
activities = sys.argv[8].split(',') if len(sys.argv) > 8 and sys.argv[8] else []
jobs = sys.argv[9].split(',') if len(sys.argv) > 9 and sys.argv[9] else []
android = '{http://schemas.android.com/apk/res/android}'
root = ET.parse(manifest).getroot()
namespace = root.get('package', '')


def qualified(component):
    name = component.get(android + 'name', '')
    if name.startswith('.'):
        name = namespace + name
    elif '.' not in name:
        name = namespace + '.' + name
    return name


receivers = {}
for receiver in root.findall('application/receiver'):
    name = qualified(receiver)
    if name in receivers:
        raise SystemExit(f'Duplicate Android receiver {name}')
    receivers[name] = receiver

names = selected.split(',') if selected else []
node = root.find('application')
if application:
    if node is None or application != qualified(node) or application in receivers:
        raise SystemExit(f'Expected a distinct manifest application for {application}')
if len(set(names)) != len(names):
    raise SystemExit('Duplicate ZX broadcast receiver')
components = {name: 'ZxBroadcastReceiver' for name in names}
if application:
    components[application] = 'ZxApplication'
declared = {}
if services or jobs:
    for service in root.findall('application/service'):
        name = qualified(service)
        if name in declared:
            raise SystemExit(f'Duplicate Android service {name}')
        declared[name] = service
    for name in services:
        if name in components or name in receivers or (node is not None and name == qualified(node)):
            raise SystemExit(f'Duplicate ZX component {name}')
        components[name] = 'ZxService'
    for name in jobs:
        if name in components or name in receivers or (node is not None and name == qualified(node)):
            raise SystemExit(f'Duplicate ZX component {name}')
        components[name] = 'ZxJobService'
if activities:
    manifest_activities = {}
    occupied = {qualified(item) for item in root.findall('application/*')
                if item.tag in ('receiver', 'service', 'provider', 'activity-alias')}
    if node is not None:
        occupied.add(qualified(node))
    for activity in root.findall('application/activity'):
        name = qualified(activity)
        if name in manifest_activities:
            raise SystemExit(f'Duplicate Android activity {name}')
        manifest_activities[name] = activity
    for name in activities:
        if name in components or name in occupied:
            raise SystemExit(f'Duplicate ZX component {name}')
        if name in ('com.ziran.app.ZxActivity', 'com.ziran.app.LoveActivity', 'com.ziran.app.RunnerActivity'):
            raise SystemExit(f'Reserved Android host class {name}')
        components[name] = 'ZxActivity'
for name, base in components.items():
    if not re.fullmatch(r'[A-Za-z_][A-Za-z_0-9]*(?:\.[A-Za-z_][A-Za-z_0-9]*)+', name):
        raise SystemExit(f'Invalid ZX component name {name}')
    if name == application:
        continue
    if base == 'ZxActivity':
        activity = manifest_activities.get(name)
        if activity is None or activity.get(android + 'exported') not in ('true', 'false'):
            raise SystemExit(f'Expected a manifest activity with explicit android:exported for {name}')
        continue
    if base == 'ZxService':
        if name not in declared or declared[name].get(android + 'exported') != 'false':
            raise SystemExit(f'Expected a private manifest service for {name}')
        continue
    if base == 'ZxJobService':
        # Only Android's job scheduler can bind a service with this permission.
        job = declared.get(name)
        if (job is None or job.get(android + 'exported') not in ('true', 'false')
                or job.get(android + 'permission') != 'android.permission.BIND_JOB_SERVICE'):
            raise SystemExit('Expected a manifest service with explicit android:exported and '
                             f'android.permission.BIND_JOB_SERVICE for {name}')
        continue
    if name not in receivers or receivers[name].get(android + 'exported') != 'false':
        raise SystemExit(f'Expected a private manifest receiver for {name}')

info = json.loads(subprocess.check_output([compiler, 'inspect', image]))
exports = {item['name']: item.get('type') for item in info['modules'][info['root']]['exports']}
signatures = {'AndroidBroadcastService': '(string) => string',
              'AndroidBroadcastServiceFrame': '() => boolean'} if names else {}
if application:
    signatures['AndroidApplicationService'] = '(string) => string'
if services or jobs:
    signatures['AndroidStartedService'] = '(string) => string'
    if 'AndroidStartedServiceFrame' in exports:
        signatures['AndroidStartedServiceFrame'] = '() => boolean'
if activities:
    symbol = 'AndroidCurrentActivityService'
    if info['view'] < 0:
        raise SystemExit('ZX activities require a window')
    if symbol in exports:
        signatures[symbol] = '(() => void, [unknown] | null | undefined) => unknown'
    elif not any(item['name'] == symbol and item['kind'] == 'dynamic'
                 for index, module in enumerate(info['modules']) if index != info['root']
                 for item in module['exports']):
        raise SystemExit(f'ZX activities require {symbol}')
if names and 'AndroidBroadcastResultService' in exports:
    signatures['AndroidBroadcastResultService'] = '(string) => string'
for symbol, signature in signatures.items():
    if exports.get(symbol) != signature:
        raise SystemExit(f'ZX components require {symbol} with type {signature}')

with (Path(build) / 'services.java').open('a') as java:
    for name, base in components.items():
        package, simple = name.rsplit('.', 1)
        source = Path(build) / 'receivers' / Path(*package.split('.')) / (simple + '.java')
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(f'package {package};\n'
                          f'public final class {simple} extends com.ziran.app.{base} {{}}\n')
        print(source.resolve(), file=java)
