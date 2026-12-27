"""Exercise service providers and receivers, package overrides and app-owned declarations."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
ANDROID = 'http://schemas.android.com/apk/res/android'
NAME = f'{{{ANDROID}}}name'
PROVIDER = dict(name='com.ziran.modules.Print$PdfProvider',
                authorities='${applicationId}.ziran.print', exported=False,
                grantUriPermissions=True)


def merge(providers, application='', override='', success=True, receivers=(), namespace=''):
    with tempfile.TemporaryDirectory(prefix='ziran-manifest-') as directory:
        base = Path(directory)
        source, permissions, output, declarations = (
            base / name for name in ('input.xml', 'permissions', 'output.xml', 'providers'))
        source.write_text(f'<manifest xmlns:android="{ANDROID}" package="xyz.waozi.diary">'
                          '<uses-sdk android:minSdkVersion="21"/>'
                          f'<application>{application}</application></manifest>')
        permissions.write_text('android.permission.CAMERA\nandroid.permission.CAMERA\n')
        declarations.write_text('\n'.join(json.dumps(item) for item in providers))
        registered = base / 'receivers'
        registered.write_text('\n'.join(json.dumps(item) for item in receivers))
        result = subprocess.run([sys.executable, str(ROOT / 'android/permissions.py'),
                                 str(source), str(permissions), str(output), 'standard',
                                 '28', str(declarations), override, str(registered), namespace],
                                capture_output=True, text=True)
        assert (result.returncode == 0) == success, result.stderr
        return ET.parse(output).getroot() if success else None


root = merge([PROVIDER, PROVIDER], override='xyz.waozi.diary.test')
assert len(root.findall('uses-permission')) == 1
assert root.find('uses-sdk').get(f'{{{ANDROID}}}minSdkVersion') == '28'
items = root.findall('application/provider')
assert len(items) == 1
assert items[0].get(NAME) == PROVIDER['name']
assert items[0].get(f'{{{ANDROID}}}authorities') == 'xyz.waozi.diary.test.ziran.print'
assert items[0].get(f'{{{ANDROID}}}exported') == 'false'
assert items[0].get(f'{{{ANDROID}}}grantUriPermissions') == 'true'
existing = ('<provider android:name="com.ziran.modules.Print$PdfProvider" '
            'android:authorities="xyz.waozi.diary.ziran.print" '
            'android:exported="false" android:grantUriPermissions="true" '
            'android:permission="xyz.owner.ACCESS"/>')
root = merge([PROVIDER], application=existing)
assert len(root.findall('application/provider')) == 1
assert root.find('application/provider').get(f'{{{ANDROID}}}permission') == 'xyz.owner.ACCESS'
merge([PROVIDER], application=existing.replace('exported="false"', 'exported="true"'), success=False)
merge([PROVIDER], application=existing.replace('Print$PdfProvider', 'Other'), success=False)
merge([{**PROVIDER, 'exported': 'false'}], success=False)
merge([{**PROVIDER, 'authorities': '${unknown}.print'}], success=False)
merge([{**PROVIDER, 'name': 'not/a/class'}], success=False)
merge([{**PROVIDER, 'extra': True}], success=False)
assert not merge([]).findall('application/provider')


def actions(root):
    return {item.get(NAME): (item.get(f'{{{ANDROID}}}exported'),
                             [action.get(NAME) for action in item.iter('action')])
            for item in root.findall('application/receiver')}


# The alarm service brings its own receivers, so an app cannot forget them.
service = json.loads((ROOT / 'modules/host/alarms/service.json').read_text())
RECEIVERS = service['android']['receivers']
ALARM, BOOT = 'com.ziran.modules.AlarmReceiver', 'com.ziran.modules.BootReceiver'
BOOTED = 'android.intent.action.BOOT_COMPLETED'
expected = {ALARM: ('false', []), BOOT: ('true', [
    BOOTED, 'android.intent.action.MY_PACKAGE_REPLACED',
    'android.intent.action.TIME_SET', 'android.intent.action.TIMEZONE_CHANGED'])}
for item in RECEIVERS:
    source = item['name'].rsplit('.', 1)[1] + '.java'
    assert 'java/' + source in service['android']['java']
assert actions(merge([], receivers=RECEIVERS + RECEIVERS)) == expected
own = (f'<receiver android:name="{ALARM}" android:exported="false"/>'
       f'<receiver android:name="{BOOT}" android:exported="true"><intent-filter>'
       f'<action android:name="{BOOTED}"/></intent-filter></receiver>')
assert actions(merge([], application=own, receivers=RECEIVERS)) == expected
for wrong in (own.replace('exported="true"', 'exported="false"'),
              own.replace('exported="false"', 'exported="false" android:enabled="false"'),
              own + own):
    merge([], application=wrong, success=False, receivers=RECEIVERS)
merge([], success=False, receivers=[{'name': ALARM}])
merge([], success=False, receivers=[{'name': ALARM, 'exported': False, 'actions': 'x'}])
# Resolve app-owned names before provider and receiver deduplication.
namespace = 'xyz.waozi.diary'
local = dict(name=namespace + '.AlarmReceiver', exported=False)
relative = '<receiver android:name=".AlarmReceiver" android:exported="false"/>'
root = merge([], relative, namespace + '.debug', receivers=[local], namespace=namespace)
assert actions(root) == {local['name']: ('false', [])}
merge([], relative, receivers=[dict(local, exported=True)], namespace=namespace, success=False)
merge([], namespace='xyz.waozi.other', success=False)
merge([], namespace='bad/namespace', success=False)
merge([], '<service android:name=".bad/name"/>', namespace=namespace, success=False)
root = merge([], '<activity android:name="Home" android:parentActivityName=".Parent"/>'
             '<activity-alias android:name=".Link" android:targetActivity="Home"/>'
             '<service android:name="external.lib.Service"/>', namespace=namespace)
assert root.find('application/activity').get(NAME) == namespace + '.Home'
assert root.find('application/activity').get(f'{{{ANDROID}}}parentActivityName') == namespace + '.Parent'
assert root.find('application/activity-alias').get(f'{{{ANDROID}}}targetActivity') == namespace + '.Home'
assert root.find('application/service').get(NAME) == 'external.lib.Service'
print('Android service manifest checks passed')
