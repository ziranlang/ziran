"""Exercise service providers, package overrides and app-owned declarations."""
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


def merge(providers, application='', override='', success=True):
    with tempfile.TemporaryDirectory(prefix='ziran-manifest-') as directory:
        base = Path(directory)
        source, permissions, output, declarations = (
            base / name for name in ('input.xml', 'permissions', 'output.xml', 'providers'))
        source.write_text(f'<manifest xmlns:android="{ANDROID}" package="xyz.waozi.diary">'
                          '<uses-sdk android:minSdkVersion="21"/>'
                          f'<application>{application}</application></manifest>')
        permissions.write_text('android.permission.CAMERA\nandroid.permission.CAMERA\n')
        declarations.write_text('\n'.join(json.dumps(item) for item in providers))
        result = subprocess.run([sys.executable, str(ROOT / 'android/permissions.py'),
                                 str(source), str(permissions), str(output), 'standard',
                                 '28', str(declarations), override],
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
print('Android service manifest provider checks passed')
