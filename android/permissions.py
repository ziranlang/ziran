"""Merge service declarations without overriding the application's manifest."""
from pathlib import Path
import json
import re
import sys
from xml.etree import ElementTree as ET

source, permissions, output, edition = sys.argv[1:5]
minimum = int(sys.argv[5]) if len(sys.argv) > 5 else 21
providers = Path(sys.argv[6]) if len(sys.argv) > 6 else None
application_id = sys.argv[7] if len(sys.argv) > 7 else ''
receivers = Path(sys.argv[8]) if len(sys.argv) > 8 else None
namespace = sys.argv[9] if len(sys.argv) > 9 else ''
android = 'http://schemas.android.com/apk/res/android'
tools = 'http://schemas.android.com/tools'
ET.register_namespace('android', android)
ET.register_namespace('tools', tools)
manifest = ET.parse(source)
root = manifest.getroot()
# aapt2's --min-sdk-version only supplies a missing value. A host manifest
# can already declare API 21 even when the selected native code needs 28.
if minimum > 21:
    sdk = root.find('uses-sdk')
    if sdk is None:
        sdk = ET.SubElement(root, 'uses-sdk')
    key = f'{{{android}}}minSdkVersion'
    sdk.set(key, str(max(minimum, int(sdk.get(key, '1')))))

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

CLASS = r'[a-zA-Z_$][a-zA-Z0-9_$]*(?:\.[a-zA-Z_$][a-zA-Z0-9_$]*)+'
application = root.find('application')
if namespace:
    # AGP manifests can omit package. Component names are relative to the
    # source namespace, even when a variant adds an application ID suffix.
    if not re.fullmatch(r'[a-zA-Z][a-zA-Z0-9_]*(?:\.[a-zA-Z][a-zA-Z0-9_]*)+', namespace):
        raise ValueError('invalid Android source namespace')
    if root.get('package', namespace) != namespace:
        raise ValueError('Android source namespace conflicts with manifest package')
    root.set('package', namespace)
    if application is None:
        raise ValueError('Android source namespace requires an application')

    def qualify(element, attribute):
        key = f'{{{android}}}{attribute}'
        value = element.get(key)
        if value is None:
            return
        if value.startswith('.'):
            value = namespace + value
        elif '.' not in value:
            value = namespace + '.' + value
        if not re.fullmatch(CLASS, value):
            raise ValueError('invalid Android component class ' + value)
        element.set(key, value)

    for attribute in ('name', 'backupAgent', 'appComponentFactory', 'manageSpaceActivity', 'zygotePreloadName'):
        qualify(application, attribute)
    for component in application:
        if component.tag in ('activity', 'activity-alias', 'service', 'receiver', 'provider'):
            qualify(component, 'name')
        if component.tag in ('activity', 'activity-alias'):
            qualify(component, 'parentActivityName')
        if component.tag == 'activity-alias':
            qualify(component, 'targetActivity')
    for instrumentation in root.findall('instrumentation'):
        qualify(instrumentation, 'name')

if providers is not None and providers.exists():
    for line in providers.read_text().splitlines():
        if not line.strip():
            continue
        entry = json.loads(line)
        keys = {'name', 'authorities', 'exported', 'grantUriPermissions'}
        if not isinstance(entry, dict) or set(entry) != keys:
            raise ValueError('invalid Android provider declaration')
        if not isinstance(entry['name'], str) or not re.fullmatch(CLASS, entry['name']):
            raise ValueError('invalid Android provider class')
        authority = entry['authorities']
        if not isinstance(authority, str):
            raise ValueError('invalid Android provider authority')
        authority = authority.replace('${applicationId}', application_id or root.get('package', ''))
        if not re.fullmatch(r'[a-zA-Z0-9_]+(?:\.[a-zA-Z0-9_]+)+', authority):
            raise ValueError('invalid Android provider authority')
        if any(type(entry[key]) is not bool for key in ('exported', 'grantUriPermissions')):
            raise ValueError('invalid Android provider flags')
        attributes = {name: entry['name'], f'{{{android}}}authorities': authority}
        for key in ('exported', 'grantUriPermissions'):
            attributes[f'{{{android}}}{key}'] = str(entry[key]).lower()
        if application is None:
            raise ValueError('Android service provider requires an application')
        existing = [item for item in application.findall('provider')
                    if item.get(name) == entry['name'] or
                    authority in item.get(f'{{{android}}}authorities', '').split(';')]
        if existing:
            if len(existing) != 1 or any(existing[0].get(key) != value
                                         for key, value in attributes.items()):
                raise ValueError('conflicting Android service provider')
        else:
            ET.SubElement(application, 'provider', attributes)
if receivers is not None and receivers.exists():
    for line in receivers.read_text().splitlines():
        if not line.strip():
            continue
        entry = json.loads(line)
        if not isinstance(entry, dict) or set(entry) - {'actions'} != {'name', 'exported'}:
            raise ValueError('invalid Android receiver declaration')
        if not isinstance(entry['name'], str) or not re.fullmatch(CLASS, entry['name']):
            raise ValueError('invalid Android receiver class')
        actions = entry.get('actions', [])
        if type(entry['exported']) is not bool or not isinstance(actions, list) or any(
                not isinstance(action, str) or not re.fullmatch(r'[a-zA-Z0-9_.]+', action)
                for action in actions):
            raise ValueError('invalid Android receiver declaration')
        if application is None:
            raise ValueError('Android service receiver requires an application')
        exported = str(entry['exported']).lower()
        existing = [item for item in application.findall('receiver')
                    if item.get(name) == entry['name']]
        if existing:
            if (len(existing) != 1 or existing[0].get(f'{{{android}}}exported') != exported or
                    existing[0].get(f'{{{android}}}enabled', 'true') != 'true' or
                    existing[0].get(f'{{{tools}}}node') == 'remove'):
                raise ValueError('conflicting Android service receiver ' + entry['name'])
            receiver = existing[0]
        else:
            receiver = ET.SubElement(application, 'receiver',
                                     {name: entry['name'], f'{{{android}}}exported': exported})
        # A filter with <data> only matches intents that carry it.
        known = {action.get(name) for item in receiver.findall('intent-filter')
                 if item.find('data') is None for action in item.findall('action')}
        missing = [action for action in dict.fromkeys(actions) if action not in known]
        if missing:
            intents = ET.SubElement(receiver, 'intent-filter')
            for action in missing:
                ET.SubElement(intents, 'action', {name: action})
manifest.write(output, encoding='utf-8', xml_declaration=True)
