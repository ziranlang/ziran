"""Inventory the pinned Android SDK public API from the installed android.jar.

The pinned platform and the exact sha256 of its android.jar live in pin.json.
Every run re-derives the public API surface (public and protected types,
constructors, methods and fields, excluding synthetic and bridge members) by
decoding each class file inside the installed jar.  Decoded entries are
inventoried only. The behavior runner independently compiles Android
constant, class identity and enum probes with javac and Ziran, comparing ZX, native and portable
execution. --inventory-only checks the pin without exercising any APIs.
"""
import argparse
import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
PIN_PATH = HERE / 'pin.json'

ACC_PUBLIC = 0x0001
ACC_PROTECTED = 0x0004
ACC_BRIDGE = 0x0040
ACC_SYNTHETIC = 0x1000

JAR = 'android.jar'


class ParseError(Exception):
    pass


class Reader:
    __slots__ = ('data', 'pos')

    def __init__(self, data):
        self.data = data
        self.pos = 0

    def u1(self):
        value = self.data[self.pos]
        self.pos += 1
        return value

    def u2(self):
        value = struct.unpack_from('>H', self.data, self.pos)[0]
        self.pos += 2
        return value

    def u4(self):
        value = struct.unpack_from('>I', self.data, self.pos)[0]
        self.pos += 4
        return value

    def skip(self, count):
        self.pos += count


def constant_pool(reader, *, members=False):
    count = reader.u2()
    pool = [None] * count
    index = 1
    while index < count:
        tag = reader.u1()
        if tag == 1:
            length = reader.u2()
            pool[index] = ('utf8', reader.data[reader.pos:reader.pos + length])
            reader.skip(length)
        elif tag in (3, 4, 5, 6):
            fmt = {3: '>i', 4: '>f', 5: '>q', 6: '>d'}[tag]
            size = struct.calcsize(fmt)
            pool[index] = ('value', struct.unpack_from(fmt, reader.data, reader.pos)[0])
            reader.skip(size)
            if tag in (5, 6):
                index += 1
        elif tag in (7, 8, 16, 19, 20):
            pool[index] = ('ref', reader.u2())
        elif members and tag in (9, 10, 11, 12):
            pool[index] = (tag, reader.u2(), reader.u2())
        elif tag in (9, 10, 11, 12, 17, 18):
            reader.skip(4)
        elif tag == 15:
            reader.skip(3)
        else:
            raise ParseError('unknown constant pool tag %d' % tag)
        index += 1
    return pool


def utf8(pool, index):
    entry = pool[index]
    if entry is None or entry[0] != 'utf8':
        raise ParseError('constant %d is not utf8' % index)
    return entry[1]


def class_bytes(pool, index):
    entry = pool[index]
    if entry is None or entry[0] != 'ref':
        raise ParseError('constant %d is not a class' % index)
    return utf8(pool, entry[1])


def parse_class(data, entry, with_constants=False, type_info=None, *, inspect_code=None):
    """Decode one class file into (access, name, fields, methods)."""
    reader = Reader(data)
    if reader.u4() != 0xCAFEBABE:
        raise ParseError('bad magic')
    reader.u2()  # minor version
    reader.u2()  # major version
    pool = constant_pool(reader, members=inspect_code is not None)
    access = reader.u2()
    this_index = reader.u2()
    name = class_bytes(pool, this_index)
    parent = reader.u2()
    interfaces = reader.u2()
    if type_info is None:
        reader.skip(2 * interfaces)
    else:
        bases = [parent, *(reader.u2() for _ in range(interfaces))]
        type_info['bases'] = [class_bytes(pool, i).decode('ascii') for i in bases if i]

    def table(fields=False):
        rows = []
        for _ in range(reader.u2()):
            flags = reader.u2()
            name = utf8(pool, reader.u2())
            descriptor = utf8(pool, reader.u2())
            constant = None
            for _ in range(reader.u2()):
                attribute = utf8(pool, reader.u2())
                size = reader.u4()
                if not fields and inspect_code is not None and attribute == b'Code':
                    if size < 8:
                        raise ParseError('truncated Code attribute')
                    length, = struct.unpack_from('>I', data, reader.pos + 4)
                    if length + 8 > size:
                        raise ParseError('invalid Code length')
                    inspect_code(name, descriptor, data[reader.pos + 8:reader.pos + 8 + length], pool)
                    reader.skip(size)
                elif fields and with_constants and attribute == b'ConstantValue':
                    if size != 2:
                        raise ParseError('invalid ConstantValue attribute')
                    value = pool[reader.u2()]
                    if value[0] == 'ref':
                        raw = utf8(pool, value[1]).replace(b'\xc0\x80', b'\0')
                        constant = raw.decode('utf-8', 'surrogatepass')
                        constant = constant.encode('utf-16', 'surrogatepass').decode('utf-16', 'surrogatepass')
                    elif value[0] == 'value':
                        constant = value[1]
                    else:
                        raise ParseError('invalid ConstantValue entry')
                else:
                    reader.skip(size)
            rows.append((flags, name, descriptor, constant) if fields and with_constants
                        else (flags, name, descriptor))
        return rows

    fields = table(True)
    methods = table()
    public_owner = bool(access & ACC_PUBLIC)
    modifiers = access & ~0x0020  # ACC_SUPER is not a Java class modifier.
    for _ in range(reader.u2()):
        attribute = utf8(pool, reader.u2())
        size = reader.u4()
        if (with_constants or type_info is not None) and attribute == b'InnerClasses':
            start = reader.pos
            for _ in range(reader.u2()):
                inner = reader.u2()
                reader.u2()  # outer_class_info_index
                reader.u2()  # inner_name_index
                flags = reader.u2()
                if inner:
                    nested = class_bytes(pool, inner)
                    if name == nested:
                        modifiers = flags
                    if name == nested or name.startswith(nested + b'$'):
                        public_owner = public_owner and bool(flags & ACC_PUBLIC)
            if reader.pos - start != size:
                raise ParseError('invalid InnerClasses attribute')
        else:
            reader.skip(size)
    if type_info is not None:
        type_info['modifiers'] = modifiers
        if not public_owner:
            type_info['binary_only'] = True
    if with_constants and not public_owner and type_info is None:
        fields = [(flags, field, descriptor, None) for flags, field, descriptor, value in fields]
    if reader.pos != len(data):
        raise ParseError('trailing bytes')
    if name != entry[:-6].encode('ascii'):
        raise ParseError('class %r does not match zip entry %r' % (name, entry))
    return access, name.decode('ascii'), fields, methods


def valid_internal(name):
    if not name or b';' in name or b'[' in name:
        return False
    return all(name.split(b'/'))


def valid_field_descriptor(descriptor):
    index = 0
    size = len(descriptor)
    while index < size and descriptor[index] == 0x5B:  # '['
        index += 1
    if index >= size:
        return False
    tag = descriptor[index]
    if tag in b'BCDFIJSZ':
        return index == size - 1
    if tag == 0x4C:  # 'L'
        end = descriptor.find(b';', index)
        return (end == size - 1 and end > index + 1
                and valid_internal(descriptor[index + 1:end]))
    return False


def valid_method_descriptor(descriptor):
    if not descriptor or descriptor[0] != 0x28:  # '('
        return False
    index = 1
    size = len(descriptor)
    while index < size and descriptor[index] != 0x29:
        start = index
        while index < size and descriptor[index] == 0x5B:
            index += 1
        if index >= size:
            return False
        tag = descriptor[index]
        if tag in b'BCDFIJSZ':
            index += 1
        elif tag == 0x4C:
            end = descriptor.find(b';', index)
            if end < 0:
                return False
            index = end + 1
        else:
            return False
        if index == start:
            return False
    if index >= size or descriptor[index] != 0x29:
        return False
    rest = descriptor[index + 1:]
    return rest == b'V' or valid_field_descriptor(rest)


def visible(flags):
    return bool(flags & (ACC_PUBLIC | ACC_PROTECTED)
                and not flags & ACC_SYNTHETIC)


def properties(path):
    values = {}
    for line in path.read_text(encoding='utf-8', errors='replace').splitlines():
        if '=' in line and not line.startswith('#'):
            key, value = line.split('=', 1)
            values[key.strip()] = value.strip()
    return values


def sdk_roots():
    roots = []
    for variable in ('ANDROID_SDK_ROOT', 'ANDROID_HOME'):
        value = os.environ.get(variable)
        if value:
            roots.append(Path(value))
    roots.append(Path.home() / 'Android' / 'Sdk')
    return roots


def resolve_jar(pin):
    relative = Path('platforms') / pin['platform'] / JAR
    checked = []
    for root in sdk_roots():
        candidate = root / relative
        checked.append(str(candidate))
        if candidate.is_file():
            return candidate
    raise SystemExit('pinned android.jar not found; checked: ' + ', '.join(checked))


def scan(jar_path):
    """Decode every class file and count only validated public API elements."""
    counts = {'type': 0, 'constructor': 0, 'method': 0, 'field': 0}
    failures = []
    packages = set()
    class_files = 0
    skipped = 0
    with zipfile.ZipFile(jar_path) as archive:
        entries = sorted(name for name in archive.namelist()
                         if name.endswith('.class')
                         and name != 'module-info.class'
                         and not name.startswith('META-INF/'))
        for entry in entries:
            class_files += 1
            try:
                access, name, fields, methods = parse_class(archive.read(entry), entry)
            except ParseError as error:
                failures.append({'element': entry, 'reason': str(error)})
                continue
            if not visible(access):
                skipped += 1
                continue
            counts['type'] += 1
            packages.add(name[:name.rfind('/')])
            for flags, member, descriptor in fields:
                if not visible(flags):
                    continue
                counts['field'] += 1
                if not valid_field_descriptor(descriptor):
                    failures.append({'element': '%s#%s:%s' % (
                        name, decode_latin(member), decode_latin(descriptor)),
                        'reason': 'invalid field descriptor'})
            for flags, member, descriptor in methods:
                if member == b'<clinit>' or not visible(flags) or flags & ACC_BRIDGE:
                    continue
                kind = 'constructor' if member == b'<init>' else 'method'
                counts[kind] += 1
                if not valid_method_descriptor(descriptor):
                    failures.append({'element': '%s#%s%s' % (
                        name, decode_latin(member), decode_latin(descriptor)),
                        'reason': 'invalid method descriptor'})
    return counts, failures, len(packages), class_files, skipped


def decode_latin(raw):
    return raw.decode('latin-1')


def load_pin():
    if not PIN_PATH.is_file():
        raise SystemExit('missing pin file: %s' % PIN_PATH)
    pin = json.loads(PIN_PATH.read_text())
    for key in ('platform', 'sha256', 'reference'):
        if key not in pin:
            raise SystemExit('pin file lacks %s' % key)
    return pin


def sha256_of(path):
    digest = hashlib.sha256()
    with open(path, 'rb') as handle:
        for block in iter(lambda: handle.read(1 << 20), b''):
            digest.update(block)
    return digest.hexdigest()


def verify(jar_path, pin):
    digest = sha256_of(jar_path)
    if digest != pin['sha256']:
        raise SystemExit('android.jar sha256 mismatch: %s != %s'
                         % (digest, pin['sha256']))
    counts, failures, package_count, class_files, skipped = scan(jar_path)
    if counts != pin['reference']:
        raise SystemExit('pinned reference counts do not match the pinned jar; '
                         'regenerate pin.json with --refresh-pin')
    total = sum(counts.values())
    return {
        'name': 'android',
        'version': '%s (API %s)' % (pin['android_version'], pin['api_level']),
        'total': total,
        'verified': 0,
        'missing': total,
        'details': {
            'platform': pin['platform'],
            'platform_revision': pin['platform_revision'],
            'jar': JAR,
            'ziran_runtime_probes': {'defined': 0, 'verified': 0},
            'inventory_integrity': {
                'sha256_match': digest == pin['sha256'],
                'jar_sha256': digest,
                'jar_bytes': jar_path.stat().st_size,
                'class_files': class_files,
                'packages': package_count,
                'uncounted_classes': skipped,
                'decoded_elements': total,
                'decode_failures': len(failures),
                'kinds': counts,
                'failures': failures[:20],
            },
        },
    }


def refresh_pin():
    if not PIN_PATH.is_file():
        raise SystemExit('pin.json must exist with the pinned platform before refreshing')
    pin = load_pin()
    jar_path = resolve_jar(pin)
    digest = sha256_of(jar_path)
    if pin.get('sha256') not in (None, digest):
        raise SystemExit('android.jar sha256 mismatch: %s != %s'
                         % (digest, pin['sha256']))
    counts, failures, package_count, class_files, skipped = scan(jar_path)
    if failures:
        for failure in failures[:10]:
            print(failure, file=sys.stderr)
        raise SystemExit('%d elements failed validation; refusing to pin' % len(failures))
    manifest = properties(jar_path.parent / 'source.properties')
    pin.update({
        'sha256': digest,
        'jar_bytes': jar_path.stat().st_size,
        'android_version': manifest.get('Platform.Version', pin.get('android_version')),
        'api_level': manifest.get('AndroidVersion.ApiLevel', pin.get('api_level')),
        'platform_revision': int(manifest.get('Pkg.Revision', 0)) or pin.get('platform_revision'),
        'class_files': class_files,
        'uncounted_classes': skipped,
        'packages': package_count,
        'reference': counts,
    })
    PIN_PATH.write_text(json.dumps(pin, indent=2, sort_keys=True) + chr(10))
    print('pinned %s: %d public API elements, sha256 %s'
          % (pin['platform'], sum(counts.values()), digest))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--json', action='store_true',
                        help='print the report as one JSON object')
    parser.add_argument('--refresh-pin', action='store_true',
                        help='recompute sha256 and reference counts from the installed jar')
    parser.add_argument('--report', type=Path, help='run behavior comparisons and save the measured report')
    parser.add_argument('--inventory-only', action='store_true', help='check the SDK pin without running behavior probes')
    args = parser.parse_args()
    if args.inventory_only and args.report:
        parser.error('--report cannot be combined with --inventory-only')
    if args.refresh_pin:
        refresh_pin()
        return 0
    if not args.inventory_only:
        with tempfile.TemporaryDirectory(prefix='android-report-') as directory:
            output = args.report.resolve() if args.report else Path(directory) / 'report.json'
            output.unlink(missing_ok=True)
            result = subprocess.run(['node', str(HERE / 'behavior.ts'), '--report', str(output)],
                                    stdout=sys.stderr if args.json else None)
            if not output.is_file():
                return result.returncode or 1
            report = json.loads(output.read_text())
            report['missing'] = report['total'] - report['verified']
            if args.report:
                output.write_text(json.dumps(report, separators=(',', ':')) + '\n')
            if args.json:
                print(json.dumps(report, separators=(',', ':')))
            return result.returncode
    pin = load_pin()
    jar_path = resolve_jar(pin)
    report = verify(jar_path, pin)
    if args.json:
        print(json.dumps(report))
    else:
        details = report['details']
        print('Android %s, platform %s rev %s'
              % (report['version'], details['platform'], details['platform_revision']))
        print('%d public API elements in %d class files, %d packages, sha256 %s'
              % (report['total'], details['inventory_integrity']['class_files'],
                 details['inventory_integrity']['packages'],
                 details['inventory_integrity']['jar_sha256'][:12]))
        for kind in ('type', 'constructor', 'method', 'field'):
            print('%-12s %6d' % (kind, details['inventory_integrity']['kinds'][kind]))
        print('%d inventoried, %d verified, %d missing; inventory-only run (use --report for behavior)'
              % (report['total'], report['verified'], report['missing']))
        print('integrity: sha256 %s, %d decode failures, %d non-public classes uncounted'
              % ('match' if details['inventory_integrity']['sha256_match'] else 'MISMATCH',
                 details['inventory_integrity']['decode_failures'],
                 details['inventory_integrity']['uncounted_classes']))
        for failure in details['inventory_integrity']['failures']:
            print('%s %s' % (failure['element'], failure['reason']), file=sys.stderr)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
