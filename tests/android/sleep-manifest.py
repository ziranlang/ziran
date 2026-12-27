"""Link Sleep's original manifest and resources for each installed package ID.

This checks binary manifest and resource tables only. It never installs the
resource archive or treats it as a compiled application.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
ANDROID = '{http://schemas.android.com/apk/res/android}'
NAME = ANDROID + 'name'


def run(*args):
    return subprocess.check_output(args, cwd=ROOT, text=True, timeout=60)


def verify(project, work):
    sdk = Path(os.environ.get('ANDROID_SDK_ROOT') or os.environ.get('ANDROID_HOME') or Path.home() / 'Android/Sdk')
    aapt = sdk / 'build-tools/36.0.0/aapt2'
    jar = sdk / 'platforms/android-36/android.jar'
    build = (ROOT / 'android/build.sh').read_text()
    start = build.index('android_launcher() {')
    launcher = build[start:build.index('\n}\n', start) + 3]
    main = project / 'src/main'
    source = main / 'AndroidManifest.xml'
    original = ET.parse(source).getroot()
    namespace = 'xyz.waozi.sleep'
    resources = work / 'resources.zip'
    run(aapt, 'compile', '--dir', main / 'res', '-o', resources)
    permissions = work / 'permissions'
    permissions.write_text('android.permission.BLUETOOTH_SCAN\nandroid.permission.BLUETOOTH\n')
    manifest = work / 'AndroidManifest.xml'
    archive = work / 'resources.apk'
    for suffix in ('', '.debug', '.moto.debug'):
        package = namespace + suffix
        run(sys.executable, 'android/permissions.py', source, permissions, manifest,
            'standard', '26', work / 'providers', package, work / 'receivers', namespace)
        root = ET.parse(manifest).getroot()
        assert root.get('package') == namespace
        assert [p.attrib for p in root.findall('uses-permission')] == [
            p.attrib for p in original.findall('uses-permission')]
        components = []
        for element in [original.find('application'), *original.find('application')]:
            if element.tag not in ('application', 'activity', 'activity-alias', 'service', 'receiver'):
                continue
            qualified = namespace + element.get(NAME)
            components.append(qualified)
            path = 'application' if element.tag == 'application' else 'application/' + element.tag
            matches = [item for item in root.findall(path) if item.get(NAME) == qualified]
            assert len(matches) == 1, qualified
            actual = matches[0]
            for key, value in element.attrib.items():
                if key in (NAME, ANDROID + 'targetActivity'):
                    value = namespace + value
                assert actual.get(key) == value, (qualified, key)
            if element.tag != 'application':
                assert [ET.tostring(child) for child in actual] == [ET.tostring(child) for child in element]
        assert len(root.find('application')) == len(original.find('application'))
        run(aapt, 'link', '-o', archive, '-I', jar, '--manifest', manifest, resources,
            '--min-sdk-version', '26', '--target-sdk-version', '36', '--rename-manifest-package', package)
        badging = run(aapt, 'dump', 'badging', archive)
        assert f"package: name='{package}'" in badging
        assert re.findall(r"^launchable-activity: name='([^']+)'", badging, re.M) == [namespace + '.MainActivity']
        actual = run('sh', '-eu', '-c', launcher + '\nBT=$1; APK=$2; android_launcher',
                     'launcher', aapt.parent, archive)
        assert actual.strip() == namespace + '.MainActivity'
        tree = run(aapt, 'dump', 'xmltree', '--file', 'AndroidManifest.xml', archive)
        for name in components:
            assert f'="{name}"' in tree, name
        for key, value in [('minSdkVersion', '26'), ('targetSdkVersion', '36'),
                           ('foregroundServiceType', '0x40000090')]:
            assert re.search(rf':{key}\(0x[0-9a-f]+\)={value}\b', tree), key
        table = run(aapt, 'dump', 'resources', archive)
        names = set(re.findall(r'resource 0x[0-9a-f]+ (\S+)', table))
        assert {'drawable/moon', 'drawable/coast', 'drawable/lakeside', 'drawable/widget_panel',
                'layout/sleep_widget', 'xml/sleep_widget', 'id/widget_alarm', 'id/widget_night'} <= names
        print(f'PASS {package}, {len(components)} components and {len(names)} resources')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    with tempfile.TemporaryDirectory() as directory:
        verify(parser.parse_args().sleep.resolve(), Path(directory))
