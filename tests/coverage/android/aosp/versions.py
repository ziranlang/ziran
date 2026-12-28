"""Exercise the public Android ICU VersionInfo surface from the pinned sources."""
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZipFile

from reference import ARCHIVE, SHA256, linkage, sdk

OWNER = 'android/icu/util/VersionInfo'
TYPE = 'L' + OWNER + ';'
NAME = 'IcuVersions'


def declarations(data):
    _, owner, fields, methods = sdk.parse_class(data, OWNER + '.class')
    if owner != OWNER:
        raise ValueError('Incorrect Android ICU class')
    return {linkage.symbol(owner, name.decode(), desc.decode(), field)
            for field, table in [(True, fields), (False, methods)] for flags, name, desc in table
            if flags & 1 and not flags & sdk.ACC_SYNTHETIC and not name.startswith(b'<')}


def extract(archive, platform):
    # Keep the constructors, cache, static initialization and every SDK method.
    # Exclude the diagnostic main and hidden timezone data lookup at the end.
    lines = archive.read('src/' + OWNER + '.java').decode().splitlines(keepends=True)
    body = ''.join(line for line in lines[:576] if not line.strip().startswith(
        ('import android.icu.impl.ICUData;', '@android.annotation.FlaggedApi('))) + '}\n'
    ids = declarations(platform.read(OWNER + '.class'))
    versions = {}
    for name, args in re.findall(r'^\s*(\w+)\s*=\s*getInstance\(([0-9, ]+)\);', body, re.M):
        if OWNER + '#' + name + ':' + TYPE in ids:
            parts = [int(n) for n in args.split(',')]
            if name in versions or len(parts) > 4 or any(n > 255 for n in parts):
                raise ValueError('Invalid Android ICU version ' + name)
            versions[name] = tuple(parts + [0] * (4 - len(parts)))
    if len(versions) != 40 or len(ids) != 53:
        raise ValueError('Unexpected Android ICU version inventory')
    return body, versions, ids


def fixture(versions, ids):
    prefix = OWNER.replace('/', '.') + '.'
    keys, lines, expected = [], [], []

    def emit(member, expression, value):
        keys.append(OWNER + '#' + member)
        lines.append('System.out.println(' + expression + ');')
        expected.append(str(value) + '\n')

    for name, parts in sorted(versions.items()):
        emit(name + ':' + TYPE, prefix + name + '.toString()', '.'.join(map(str, parts)))
    value = prefix + 'UNICODE_2_1_9'
    for method, number in zip(['getMajor', 'getMinor', 'getMilli', 'getMicro'], versions['UNICODE_2_1_9'], strict=True):
        emit(method + '()I', value + '.' + method + '()', number)
    emit('toString()Ljava/lang/String;', value + '.toString()', '2.1.9.0')
    emit('hashCode()I', value + '.hashCode()', 0x02010900)
    emit('equals(Ljava/lang/Object;)Z', prefix + 'UCOL_RUNTIME_VERSION.equals(' + prefix +
         'UCOL_BUILDER_VERSION) && !' + value + '.equals(null)', 'true')
    left = prefix + 'getInstance(255, 1, 2, 3)'
    right = prefix + 'getInstance(255, 1, 2, 2)'
    emit('compareTo(' + TYPE + ')I', left + '.compareTo(' + right + ') == 1 && ' +
         left + '.compareTo(' + value + ') > 0 && ' + value + '.compareTo(' + left + ') < 0', 'true')
    for count in range(1, 5):
        parts = [255, 1, 2, 3][:count]
        args = ', '.join(map(str, parts))
        emit('getInstance(' + 'I' * count + ')' + TYPE, prefix + 'getInstance(' + args + ').toString()',
             '.'.join(map(str, parts + [0] * (4 - count))))
    emit('getInstance(Ljava/lang/String;)' + TYPE, prefix + 'getInstance("2.1.9") == ' + value, 'true')
    if len(keys) != len(ids) or set(keys) != ids:
        raise ValueError('Incomplete Android ICU version bindings')
    source = 'public class ' + NAME + ' { public static void main(String[] args) {\n' + '\n'.join(lines) + '\n}}\n'
    return source, dict(ids=keys, output=''.join(expected))


def check_batches(probes, artifacts, versions, ids):
    source, probe = fixture(versions, ids)
    if probes != {NAME: probe} or artifacts.get(NAME + '.java') != sha256(source.encode()).hexdigest():
        raise ValueError('Unexpected Android ICU version probe')
    classes = {k for k in artifacts if k.startswith(('classes/android/', 'patch/'))}
    if classes != {'classes/' + OWNER + '.class'}:
        raise ValueError('Unexpected Android ICU version dependencies')


def build(directory):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(ARCHIVE) != SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    with ZipFile(ARCHIVE) as archive, ZipFile(jar) as platform:
        body, versions, ids = extract(archive, platform)
    source, probe = fixture(versions, ids)
    implementation = directory / 'VersionInfo.java'
    implementation.write_text(body)
    caller = directory / (NAME + '.java')
    caller.write_text(source)
    classes = directory / 'classes'
    javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx192m', '-d', classes]
    subprocess.run([*javac, implementation], check=True)
    subprocess.run([*javac, '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    '-cp', jar, caller], check=True)
    if not ids <= declarations((classes / (OWNER + '.class')).read_bytes()):
        raise ValueError('Missing Android ICU source declaration')
    refs = {linkage.symbol(*ref) for ref in linkage.references((classes / (NAME + '.class')).read_bytes())
            if ref[0].startswith('android/')}
    if refs != ids:
        raise ValueError('Incorrect Android ICU call sites')
    log = directory / 'versions.log'
    result = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', f'-Xlog:class+load=info:file={log}',
                                      '-cp', classes, NAME], text=True, timeout=20)
    origin = ' ' + OWNER.replace('/', '.') + ' source: ' + classes.as_uri().replace('file:///', 'file:/') + '/'
    if not any(line.endswith(origin) for line in log.read_text().splitlines()) or result != probe['output']:
        raise ValueError('Wrong Android ICU origin or output')
    return dict(source_sha256=SHA256, sdk_sha256=pin['sha256'], probes={NAME: probe})


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve())))
