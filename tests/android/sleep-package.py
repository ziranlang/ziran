"""Audit the signed Sleep test APK against the source manifest and the native ZX.

python3 -B tests/android/sleep-package.py ../../kryon/sleep IMAGE APK
This reads the final archive without installing it or running any component.
Set ZIRAN_ANDROID_PACKAGE as in the build to audit another application ID.
"""
import argparse
from collections import Counter
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
from xml.etree import ElementTree as ET
from zipfile import ZIP_STORED, ZipFile

ROOT = Path(__file__).resolve().parents[2]
ANDROID = '{http://schemas.android.com/apk/res/android}'
NAME = ANDROID + 'name'
NAMESPACE = 'xyz.waozi.sleep'
PACKAGE = os.environ.get('ZIRAN_ANDROID_PACKAGE', NAMESPACE + '.ziran')
COMPONENTS = {'activity', 'activity-alias', 'service', 'receiver', 'provider'}


def run(*args):
    return subprocess.check_output(args, text=True, cwd=ROOT, timeout=90)


def permissions(source, manifest):
    # AndroidX Core adds a signature-only permission, and the Data Transport
    # backend checks network state. Both are also in Sleep's Gradle merge.
    private = PACKAGE + '.DYNAMIC_RECEIVER_NOT_EXPORTED_PERMISSION'
    expected = {p.get(NAME): dict(p.attrib) for p in source.findall('uses-permission')}
    expected[private] = {NAME: private}
    network = 'android.permission.ACCESS_NETWORK_STATE'
    expected[network] = {NAME: network}
    for attrs in expected.values():
        if attrs.get(ANDROID + 'usesPermissionFlags') == 'neverForLocation':
            attrs[ANDROID + 'usesPermissionFlags'] = '0x10000'
    actual = [e for e in manifest if e.tag.startswith('uses-permission')]
    assert all(e.tag == 'uses-permission' for e in actual)
    assert Counter(e.get(NAME) for e in actual) == Counter(expected.keys()), 'Permission set changed'
    for item in actual:
        assert item.attrib == expected[item.get(NAME)], item.attrib
    assert [e.attrib for e in manifest.findall('permission')] == [
        {NAME: private, ANDROID + 'protectionLevel': '0x2'}]
    for feature in source.findall('uses-feature'):
        assert any(feature.attrib == e.attrib for e in manifest.findall('uses-feature')), feature.attrib
    assert all(e.get(ANDROID + 'required') == 'false' for e in manifest.findall('uses-feature'))
    for query in source.findall('queries/package'):
        assert any(query.attrib == e.attrib for e in manifest.findall('queries/package')), query.attrib


def intent_filters(component):
    def signature(element):
        return element.tag, sorted(element.attrib.items()), sorted(signature(child) for child in element)
    return sorted(signature(f) for f in component.findall('intent-filter'))


def components(original, app, classes, resources):
    flags = {'singleTop': '1', 'singleTask': '2', 'adjustResize': '0x10',
             'specialUse|microphone|connectedDevice': '0x40000090', 'mediaPlayback': '0x2'}
    assert app.get(NAME) == NAMESPACE + original.get(NAME) and app.get(NAME) in classes
    assert app.get(ANDROID + 'allowBackup') == 'false'
    assert app.get(ANDROID + 'icon') == '@ref/' + resources['drawable/moon']
    # Health Connect publishes this service through its own library manifest.
    exported = {('service', 'androidx.health.platform.client.impl.sdkservice.HealthDataSdkService')}
    for item in original:
        if item.tag not in COMPONENTS:
            continue
        name = NAMESPACE + item.get(NAME)
        matches = [e for e in app.findall(item.tag) if e.get(NAME) == name]
        assert len(matches) == 1, name
        actual = matches[0]
        if item.get(ANDROID + 'exported') == 'true':
            exported.add((item.tag, name))
        if item.tag != 'activity-alias':
            assert name in classes, f'No DEX definition for {name}'
        for key, value in item.attrib.items():
            if key in (NAME, ANDROID + 'targetActivity'):
                value = NAMESPACE + value
            assert actual.get(key) == flags.get(value, value), (name, key, actual.get(key))
        assert intent_filters(item) == intent_filters(actual), name
        for child in item.findall('meta-data') + item.findall('property'):
            attrs = dict(child.attrib)
            if ANDROID + 'resource' in attrs:
                attrs[ANDROID + 'resource'] = '@ref/' + resources[attrs[ANDROID + 'resource'][1:]]
            assert any(e.attrib == attrs for e in actual.findall(child.tag)), (name, attrs)
    public = [(e.tag, e.get(NAME)) for e in app if e.get(ANDROID + 'exported') == 'true']
    assert Counter(public) == Counter(exported), public


def sha256(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def verify_elf(abi, item, stream):
    filename = item.filename
    header = stream.read(64)
    # Android shared libraries are little-endian ELF objects. Check the actual
    # machine and word size even when every ABI directory contains the same names.
    targets = {'armeabi-v7a': (1, 40), 'arm64-v8a': (2, 183), 'x86': (1, 3),
               'x86_64': (2, 62), 'riscv64': (2, 243)}
    assert abi in targets, f'Unknown native ABI {abi}'
    assert len(header) == 64 and header[:4] == b'\x7fELF', filename
    assert header[5:7] == b'\x01\x01', f'{filename} has invalid ELF encoding'
    kind, machine, version = struct.unpack_from('<HHI', header, 16)
    assert kind == 3 and version == 1, f'{filename} is not a shared object'
    assert (header[4], machine) == targets[abi], f'{filename} does not match {abi}'

    # A matching ELF identification alone does not make the file loadable.
    wide = header[4] == 2
    offset, = struct.unpack_from('<Q' if wide else '<I', header, 32 if wide else 28)
    size, count = struct.unpack_from('<HH', header, 54 if wide else 42)
    program = struct.Struct('<II6Q' if wide else '<8I')
    assert size == program.size and offset + count * size <= item.file_size, filename
    stream.seek(offset)
    executable = dynamic = False
    for _ in range(count):
        fields = program.unpack(stream.read(size))
        segment = fields[0]
        if segment not in (1, 2):  # PT_LOAD, PT_DYNAMIC
            continue
        if wide:
            _, flags, start, _, _, length, memory, _ = fields
        else:
            _, start, _, _, length, memory, flags, _ = fields
        assert start + length <= item.file_size and length <= memory, filename
        executable |= segment == 1 and length > 0 and bool(flags & 1)
        dynamic |= segment == 2 and length > 0
    assert executable and dynamic, f'{filename} lacks executable code or dynamic linking data'
    # Finish the entry so ZipFile verifies the CRC of the actual library.
    while stream.read(128 * 1024):
        pass


def native_libraries(apk):
    with ZipFile(apk) as archive:
        assert archive.getinfo('assets/app.zx').compress_type == ZIP_STORED
        libraries = {}
        for item in archive.infolist():
            match = re.fullmatch(r'lib/([^/]+)/([^/]+\.so)', item.filename)
            if match:
                abi, name = match.groups()
                names = libraries.setdefault(abi, set())
                assert name not in names, f'Duplicate library {item.filename}'
                with archive.open(item) as stream:
                    verify_elf(abi, item, stream)
                names.add(name)
        assert {'arm64-v8a', 'armeabi-v7a'} <= libraries.keys(), sorted(libraries)
        for abi, names in libraries.items():
            assert 'libziran.so' in names, f'{abi} advertised without libziran.so'
            assert names == libraries['arm64-v8a'], (abi, names ^ libraries['arm64-v8a'])
        print(f'Checked {sum(map(len, libraries.values()))} native libraries')
        return sorted(libraries)


def verify(sleep, image, apk):
    sdk = Path(os.environ.get('ANDROID_SDK_ROOT') or os.environ.get('ANDROID_HOME') or Path.home() / 'Android/Sdk')
    tools = sdk / 'build-tools/36.0.0'
    analyzer = sdk / 'cmdline-tools/latest/bin/apkanalyzer'
    digest = sha256(apk)
    run(tools / 'apksigner', 'verify', apk)
    source = ET.parse(sleep / 'src/main/AndroidManifest.xml').getroot()
    manifest = ET.fromstring(run(analyzer, 'manifest', 'print', apk))
    assert manifest.get('package') == PACKAGE
    level = manifest.find('uses-sdk')
    assert level.get(ANDROID + 'minSdkVersion') == '26' and level.get(ANDROID + 'targetSdkVersion') == '36'
    permissions(source, manifest)
    table = run(tools / 'aapt2', 'dump', 'resources', apk)
    resources = {name: number for number, name in re.findall(r'resource (0x[0-9a-f]+) (\S+)', table)}
    assert {'drawable/moon', 'drawable/coast', 'drawable/lakeside', 'drawable/widget_panel',
            'layout/sleep_widget', 'xml/sleep_widget', 'id/widget_alarm', 'id/widget_night'} <= resources.keys()
    dex = run(analyzer, 'dex', 'packages', '--defined-only', apk)
    classes = set(re.findall(r'^C\s+d\s+.*?\s(\S+)$', dex, re.M))
    components(source.find('application'), manifest.find('application'), classes, resources)
    abis = native_libraries(apk)
    result = run('node', 'tests/android/sleep-image.mjs', image, apk)
    assert sha256(apk) == digest, 'APK changed during verification'
    print(f'PASS {PACKAGE} APK {digest} on {abis}\n{result.strip()}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('sleep', 'image', 'apk'):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    verify(args.sleep.resolve(), args.image.resolve(), args.apk.resolve())
