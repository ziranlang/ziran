"""Merge service permissions without overriding the application's manifest."""
from pathlib import Path
import re
import sys
from xml.etree import ElementTree as ET

source, permissions, output, edition = sys.argv[1:]
android = 'http://schemas.android.com/apk/res/android'
tools = 'http://schemas.android.com/tools'
ET.register_namespace('android', android)
ET.register_namespace('tools', tools)
manifest = ET.parse(source)
root = manifest.getroot()
name = f'{{{android}}}name'
declared = set()
for entry in root.findall('uses-permission'):
    declared.add(entry.get(name))
    # Gradle still needs removal markers to exclude permissions from libraries.
    # Direct aapt2 builds have no manifest merger and must omit the marker itself.
    if entry.get(f'{{{tools}}}node') == 'remove' and edition != 'gplay':
        root.remove(entry)

for permission in Path(permissions).read_text().splitlines():
    if not permission or permission in declared:
        continue
    if not re.fullmatch(r'[a-zA-Z0-9_.]+', permission):
        raise ValueError('invalid Android permission')
    ET.SubElement(root, 'uses-permission', {name: permission})
    declared.add(permission)
manifest.write(output, encoding='utf-8', xml_declaration=True)
