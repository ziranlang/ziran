"""Build host references from pinned Android 17 SDK Sources, without the stub jar at runtime."""
import json
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent
ANDROID = HERE.parent
sys.path.insert(0, str(ANDROID / 'sleep-host'))
import linkage
import run as sdk

ARCHIVE = Path.home() / '.cache/ziran/android/source-37.0_r02.zip'
SHA256 = 'a853f452b8ba94933eb56ed4e0f622991f9d6de6e0ac19923aa47414d79b9129'
PUBLIC_STATIC = sdk.ACC_PUBLIC | 0x0008
# Inclusive, one-based line ranges in this exact archive. Keep only independent
# static operations and their data. No replacement bodies or platform services.
SLICES = {
    'android/graphics/Color': [(1240, 1242), (1249, 1251), (1258, 1260), (1267, 1269),
                               (1283, 1288), (1319, 1325)],
    'android/view/View': [2116, 2122, 2137, (28974, 28976), (28982, 28984), (29002, 29022),
                          (29033, 29048), (31989, 31991), 32002, 32009, 32015, (32038, 32041),
                          (32063, 32066), (32074, 32076), (32101, 32119)],
    'android/bluetooth/BluetoothAdapter': [786, (3525, 3546)],
    'android/bluetooth/BluetoothGattDescriptor': [39, 42, 45],
}
ANNOTATIONS = ('@IntRange(from = 0, to = 255) ', '@MeasureSpecMode ',
               '@IntRange(from = 0, to = (1 << MeasureSpec.MODE_SHIFT) - 1) ')
PROBES = {'PackedColor': (6, 51), 'ViewSizing': (8, 67), 'BleConfiguration': (4, 9)}


def extract(archive, directory):
    for owner, spans in SLICES.items():
        lines = archive.read('src/' + owner + '.java').decode().splitlines(keepends=True)
        package, name = owner.rsplit('/', 1)
        source = 'package %s;\npublic class %s {\n' % (package.replace('/', '.'), name)
        for span in spans:
            first, last = (span, span) if isinstance(span, int) else span
            source += ''.join(lines[first - 1:last])
        for annotation in ANNOTATIONS:
            source = source.replace(annotation, '')
        file = directory / (name + '.java')
        file.write_text(source + '}\n')
        yield file


def verify_probe(name, classes, jar):
    data = (classes / (name + '.class')).read_bytes()
    refs = {ref for ref in linkage.references(data) if ref[0].startswith('android/')}
    count, lines = PROBES[name]
    if len(refs) != count:
        raise ValueError(f'{name}: unexpected SDK references {refs}')
    for owner, member, descriptor, field in refs:
        entry = owner + '.class'
        for code in (jar.read(entry), (classes / entry).read_bytes()):
            _, _, fields, methods = sdk.parse_class(code, entry)
            if not any(flags & PUBLIC_STATIC == PUBLIC_STATIC and key == member.encode() and desc == descriptor.encode()
                       for flags, key, desc in (fields if field else methods)):
                raise ValueError(f'Missing public static member {owner}#{member}{descriptor}')
    log = classes.parent / (name + '.log')
    output = subprocess.check_output(['java', f'-Xlog:class+load=info:file={log}',
                                      '-cp', classes, name], timeout=30).decode()
    loaded = log.read_text().splitlines()
    for owner in {ref[0] for ref in refs} | {name}:
        expected = ' ' + owner.replace('/', '.') + ' source: file:' + str(classes) + '/'
        if not any(line.endswith(expected) for line in loaded):
            raise ValueError(f'{owner} did not load from isolated classes')
    if len(output.splitlines()) != lines or (name == 'BleConfiguration' and output != 'true\n' * lines):
        raise ValueError(f'Unexpected reference output for {name}')
    return dict(ids=sorted(linkage.symbol(*ref) for ref in refs), output=output)


def build(directory):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(ARCHIVE) != SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    classes = directory / 'classes'
    classes.mkdir()
    with ZipFile(ARCHIVE) as archive:
        subprocess.run(['javac', '--release', '21', '-d', classes, *extract(archive, directory)],
                       check=True, cwd=directory)
    subprocess.run(['javac', '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    '-classpath', jar, '-d', classes, *(ANDROID / (name + '.java') for name in PROBES)],
                   check=True, cwd=directory)
    with ZipFile(jar) as platform:
        probes = {name: verify_probe(name, classes, platform) for name in PROBES}
    return dict(source_sha256=SHA256, sdk_sha256=pin['sha256'], probes=probes)


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve())))
