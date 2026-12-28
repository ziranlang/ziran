"""Android camera metadata key names from the pinned SDK source initializers."""
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZipFile

from reference import ARCHIVE, SHA256, sdk, linkage

PACKAGE = 'android/hardware/camera2/'
# Complete nested constructors, getName and toString. No native tag resolution.
KEYS = {'CameraCharacteristics': (86, 146, 183, 186),
        'CaptureResult': (80, 139, 176, 179),
        'CaptureRequest': (109, 159, 196, 199)}
NATIVE = PACKAGE + 'impl/CameraMetadataNative'
TYPES = PACKAGE + 'utils/TypeReference'


def fields(platform, owner):
    entry = owner + '.class'
    _, _, table, _ = sdk.parse_class(platform.read(entry), entry)
    return {name.decode() for flags, name, desc in table
            if flags & 0x19 == 0x19 and desc.decode() == 'L' + owner + '$Key;'}


def extract(sources, platform):
    def lines(owner):
        return sources.read('src/' + owner + '.java').decode().splitlines(keepends=True)

    # Omit TypeReference's unrelated getComponentType methods and their
    # dependency on hidden platform preconditions. Keep all reflection code
    # used by the field constructors, including generic type checks.
    types = lines(TYPES)
    files = {TYPES: ''.join(types[16:18] + types[22:206] + types[239:]).replace('@Nullable ', '')}
    files[NATIVE] = ('package android.hardware.camera2.impl;\n'
                     'import android.hardware.camera2.utils.TypeReference;\n'
                     'public class CameraMetadataNative {\n' + ''.join(lines(NATIVE)[106:204]) + '}}\n')
    values = {}
    for outer, (start, end, first, last) in KEYS.items():
        owner = PACKAGE + outer
        source = lines(owner)
        body = ''.join(source[start - 1:end] + source[first - 1:last]).replace('@NonNull ', '')
        selected = fields(platform, owner)
        initializers = {}
        for match in re.finditer(r'public static final Key<[^;=]+?> (\w+)\s*=\s*new Key<[^;=]+?>\("([\w.]+)",[^;]*?\);', ''.join(source)):
            field, name = match.groups()
            if field not in selected:
                continue
            if field in initializers or not name.startswith('android.'):
                raise ValueError('Unexpected metadata key ' + field)
            initializers[field] = match[0]
            values[owner + '#' + field + ':L' + owner + '$Key;'] = name
        if not selected or initializers.keys() != selected:
            raise ValueError((outer, len(selected), sorted(selected - initializers.keys())))
        files[owner] = ('package android.hardware.camera2;\n'
                        'import android.util.Rational;\nimport android.hardware.camera2.impl.CameraMetadataNative;\n'
                        'import android.hardware.camera2.utils.TypeReference;\n'
                        'public final class ' + outer + ' {\n' + body + '}\n' +
                        '\n'.join(initializers.values()) + '\n}\n')
    for key, text in files.items():
        files[key] = re.sub(r'^\s*@(UnsupportedAppUsage|NonNull)(?:\(.*\))?\s*$', '', text, flags=re.M)
    return files, values


def batches(values):
    probes = {}
    for outer, count in zip(KEYS, (126, 104, 69), strict=True):
        owner = PACKAGE + outer
        keys = sorted(key for key in values if key.startswith(owner + '#'))
        if len(keys) != count or len({values[k] for k in keys}) != count:
            raise ValueError('Incomplete camera metadata for ' + outer)
        for start in range(0, count, 72):
            name = outer + 'Keys' + str(start)
            group = keys[start:start + 72]
            lines, expected = [], []
            for key in group:
                field = owner.replace('/', '.') + '.' + key.split('#')[1].split(':')[0]
                lines.append(f'System.out.println({field}.getName() + "/" + {field}.toString());')
                expected.append(values[key] + '/' + outer + '.Key(' + values[key] + ')')
            if not start:
                for method, output in [('getName', values[group[0]]), ('toString', expected[0].split('/')[1])]:
                    field = owner.replace('/', '.') + '.' + group[0].split('#')[1].split(':')[0]
                    lines.append(f'System.out.println({field}.{method}());')
                    expected.append(output)
                    group.append(owner + '$Key#' + method + '()Ljava/lang/String;')
            source = f'public class {name} {{ public static void main(String[] args) {{\n' + '\n'.join(lines) + '\n}}\n'
            probes[name] = dict(ids=group, source=source, output='\n'.join(expected) + '\n')
    return probes


def check_batches(probes, artifacts, values):
    expected = batches(values)
    if probes.keys() != expected.keys():
        raise ValueError('Unexpected metadata key batches')
    for name, fixture in expected.items():
        source = fixture.pop('source')
        if probes[name] != fixture or artifacts.get(name + '.java') != sha256(source.encode()).hexdigest():
            raise ValueError('Unexpected camera metadata result for ' + name)
    if any(key.startswith(('patch/', 'classes/android/')) and
           not key.startswith('classes/' + PACKAGE) for key in artifacts):
        raise ValueError('Unexpected Android camera dependency')


def header(values):
    rows = ['/* Generated by tests/coverage/android/aosp/camera_keys.py --write-header. */',
            'static const JdkDescriptor android_camera_keys[] = {']
    fields = {key.partition(':')[0].replace('/', '.').replace('#', '.'): value for key, value in values.items()}
    if len(fields) != 299 or len(fields) != len(values):
        raise ValueError('Unexpected camera descriptor inventory')
    for path, value in sorted(fields.items()):
        kind = path.split('.')[-2]
        args = "'%s','%s'" % (kind, value)
        rows.append('{' + ','.join(map(json.dumps, (path, path, 'CameraKey', args))) + '},')
    rows.append('};')
    return '\n'.join(rows) + '\n'


def generate_header(write=False):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(ARCHIVE) != SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    with ZipFile(ARCHIVE) as sources, ZipFile(jar) as platform:
        _, values = extract(sources, platform)
    target = Path(__file__).resolve().parents[4] / 'src/compiler/frontends/java/android_camera_keys.h'
    text = subprocess.check_output(['clang-format', '--assume-filename=' + str(target)],
                                   input=header(values), text=True)
    if write:
        target.write_text(text)
    elif target.read_text() != text:
        raise ValueError('Regenerate android_camera_keys.h')


def build(directory):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(ARCHIVE) != SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    classes = directory / 'classes'
    classes.mkdir()
    with ZipFile(ARCHIVE) as sources, ZipFile(jar) as platform:
        files, values = extract(sources, platform)
        probes = batches(values)
        declarations = linkage.declarations(platform)
        for probe in probes.values():
            for key in probe['ids']:
                owner, member = key.split('#')
                if ':' not in member and key not in declarations(owner, member.split('(')[0], '()Ljava/lang/String;', False):
                    raise ValueError('Missing SDK key method ' + key)
    paths = []
    for owner, body in files.items():
        source = directory / 'src' / (owner + '.java')
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_text(body)
        paths.append(source)
    callers = []
    for name, probe in probes.items():
        source = directory / (name + '.java')
        source.write_text(probe.pop('source'))
        callers.append(source)
    javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx192m', '-cp', jar, '-d', classes]
    subprocess.run([*javac, *paths], check=True)
    subprocess.run([*javac, '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar, *callers], check=True)
    # The jar supplies metadata types for class literals and generic signatures.
    # No field or method may link to an Android stub implementation.
    for path in classes.rglob('*.class'):
        for owner, member, _, _ in linkage.references(path.read_bytes()):
            if owner.startswith('android/') and not (classes / (owner + '.class')).is_file():
                raise ValueError('Stub reference ' + owner + '#' + member)
    for name, probe in probes.items():
        refs = {linkage.symbol(*ref) for ref in linkage.references((classes / (name + '.class')).read_bytes())
                if ref[0].startswith(PACKAGE)}
        ids = set(probe['ids'])
        if not ids <= refs or {k for k in refs if ':' in k} != {k for k in ids if ':' in k}:
            raise ValueError('Incorrect camera field or method references')
        log = directory / (name + '.log')
        output = subprocess.check_output(['java', f'-Xlog:class+load=info:file={log}', '-cp',
                                          str(classes) + ':' + str(jar), name], text=True, timeout=20)
        loaded = log.read_text().splitlines()
        owner = probe['ids'][0].partition('#')[0]
        for key in (owner, owner + '$Key', NATIVE + '$Key', TYPES):
            origin = ' ' + key.replace('/', '.') + ' source: file:' + str(classes) + '/'
            if not any(line.endswith(origin) for line in loaded):
                raise ValueError('Incorrect camera class origin ' + key)
        if output != probe['output']:
            raise ValueError('Camera metadata mismatch ' + name)
    if sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android platform jar changed during reference execution')
    return dict(source_sha256=SHA256, sdk_sha256=pin['sha256'], jar=str(jar), probes=probes)


if __name__ == '__main__':
    if sys.argv[1:] == ['--write-header']:
        generate_header(write=True)
    else:
        print(json.dumps(build(Path(sys.argv[1]).resolve())))
