"""Generate private Android component classes for a checked ZX broadcast export."""
import json
from pathlib import Path
import re
import subprocess
import sys
from xml.etree import ElementTree as ET

compiler, image, manifest, build, selected = sys.argv[1:]
android = '{http://schemas.android.com/apk/res/android}'
root = ET.parse(manifest).getroot()
namespace = root.get('package', '')
receivers = {}
for receiver in root.findall('application/receiver'):
    name = receiver.get(android + 'name', '')
    if name.startswith('.'):
        name = namespace + name
    elif '.' not in name:
        name = namespace + '.' + name
    if name in receivers:
        raise SystemExit(f'Duplicate Android receiver {name}')
    receivers[name] = receiver

names = selected.split(',')
if len(set(names)) != len(names):
    raise SystemExit('Duplicate ZX broadcast receiver')
for name in names:
    if not re.fullmatch(r'[A-Za-z_][A-Za-z_0-9]*(?:\.[A-Za-z_][A-Za-z_0-9]*)+', name):
        raise SystemExit(f'Invalid ZX receiver name {name}')
    if name not in receivers or receivers[name].get(android + 'exported') != 'false':
        raise SystemExit(f'Expected a private manifest receiver for {name}')

info = json.loads(subprocess.check_output([compiler, 'inspect', image]))
exports = {item['name']: item.get('type') for item in info['modules'][info['root']]['exports']}
signatures = {'AndroidBroadcastService': '(string) => string',
              'AndroidBroadcastServiceFrame': '() => boolean'}
if 'AndroidBroadcastResultService' in exports:
    signatures['AndroidBroadcastResultService'] = '(string) => string'
for symbol, signature in signatures.items():
    if exports.get(symbol) != signature:
        raise SystemExit(f'ZX receivers require {symbol} with type {signature}')

with (Path(build) / 'services.java').open('a') as java:
    for name in names:
        package, simple = name.rsplit('.', 1)
        source = Path(build) / 'receivers' / Path(*package.split('.')) / (simple + '.java')
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(f'package {package};\n'
                          f'public final class {simple} extends com.ziran.app.ZxBroadcastReceiver {{}}\n')
        print(source.resolve(), file=java)
