"""Regression checks for Java 21, SDK stub order and Android source semantics."""
from pathlib import Path
import os
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import reference

ROOT = Path(__file__).resolve().parents[4]
SOURCE = Path(__file__).with_name('ProfileDifferences.java').resolve()


def run(directory):
    if reference.sdk.sha256_of(reference.ARCHIVE) != reference.SHA256:
        raise ValueError('Android source pin mismatch')
    patch = directory / 'patch'
    with ZipFile(reference.ARCHIVE) as archive:
        files = [archive.extract('src/java/' + name + '.java', directory) for name in
                 ('time/Duration', 'time/Instant', 'time/Month', 'time/DayOfWeek',
                  'util/SimpleTimeZone', 'net/DatagramPacket', 'time/zone/ZoneOffsetTransitionRule')]
        xml_files = [archive.extract('src/' + name + '.java', directory / 'xml') for name in
                     ('org/xml/sax/SAXException', 'org/xml/sax/SAXParseException',
                      'android/compat/annotation/UnsupportedAppUsage')]
    xml_patch = directory / 'xml-patch'
    subprocess.run(['javac', '--patch-module', 'java.xml=' + str(directory / 'xml/src'),
                    '-d', xml_patch, *xml_files], check=True)
    module = ['--patch-module', 'java.base=' + str(patch), '--patch-module', 'java.xml=' + str(xml_patch)]
    subprocess.run(['javac', '--patch-module', 'java.base=' + str(directory / 'src'),
                    '-d', patch, *files], check=True)
    subprocess.run(['javac', '-d', directory, SOURCE], check=True)
    image = directory / 'profile.zx'
    expected = {}
    for profile, options in [('jdk-21', []), ('android-37.0-source', module)]:
        oracle = subprocess.check_output(['java', *options, '-cp', directory, SOURCE.stem])
        expected[profile] = oracle
        subprocess.run([ROOT / 'build/ziran-compile', 'source', SOURCE, '-o', image], check=True,
                       env=dict(os.environ, ZIRAN_JAVA_ENUM_SDK=profile, ZIRAN_ROOT=str(ROOT)))
        output = subprocess.check_output([ROOT / 'build/ziran-run', image])
        if output != oracle:
            raise ValueError(f'{profile} expected {oracle!r}, observed {output!r}')
        print(profile, len(output.splitlines()), 'results matched')
    # The SDK jar intentionally has a different enum inventory order. Check
    # the original jar profile against its declared fields independently.
    sdk = reference.sdk
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android platform pin mismatch')
    order = []
    with ZipFile(jar) as platform:
        for name, member in [('Month', b'JANUARY'), ('DayOfWeek', b'MONDAY'),
                             ('temporal/ChronoField', b'NANO_OF_SECOND'),
                             ('zone/ZoneOffsetTransitionRule$TimeDefinition', b'UTC')]:
            entry = 'java/time/' + name + '.class'
            fields = sdk.parse_class(platform.read(entry), entry)[2]
            names = [key for flags, key, _ in fields if flags & 0x4000]
            order.append(str(names.index(member)).encode())
    subprocess.run([ROOT / 'build/ziran-compile', 'source', SOURCE, '-o', image], check=True,
                   env=dict(os.environ, ZIRAN_JAVA_ENUM_SDK='android-37.0', ZIRAN_ROOT=str(ROOT)))
    if subprocess.check_output([ROOT / 'build/ziran-run', image]).splitlines()[-len(order):] != order:
        raise ValueError('SDK jar enum ordering changed')
    print('android-37.0 enum ordinals matched')
    if len(set(expected.values())) != 2:
        raise ValueError('Profile fixtures failed to distinguish the implementations')


if __name__ == '__main__':
    with TemporaryDirectory() as scratch:
        run(Path(scratch))
