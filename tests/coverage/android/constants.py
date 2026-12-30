"""Generate the C99 Java frontend's pinned Android constant expressions and class metadata.

Android and JDK compile-time fields share one sorted index.
Behavior probes also cover fields supplied by the shared Java frontend.
Enum probes execute compiler-generated methods in the pinned jar.
"""

import argparse
from collections import defaultdict
from functools import cache
from hashlib import sha256
import json
import math
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import zipfile

import run

ROOT = Path(__file__).resolve().parents[3]
GENERATOR = ROOT / 'src/compiler/shared/jvm/generate.py'
TYPE_HEADER = ROOT / 'src/compiler/frontends/java/android_types.h'
ENUM_HEADER = TYPE_HEADER.with_name('android_enums.h')


SHARED = ROOT / 'tests/coverage/java/constants.tsv'
TYPES = {b'I': 'int', b'B': 'byte', b'S': 'short', b'C': 'char',
         b'F': 'float', b'D': 'double', b'J': 'long', b'Z': 'boolean', b'Ljava/lang/String;': 'String'}


def inherited_constants(rows, bases, declared, hidden):
    """Resolve public access paths while retaining one row per declaration."""
    @cache
    def members(owner):
        result = defaultdict(set)
        for parent in bases.get(owner, ()):
            for field, origins in members(parent).items():
                result[field].update(origins)
        # A field declaration hides inherited fields of the same name, even
        # when it is not a public compile-time constant.
        for field in declared.get(owner, ()):
            result[field] = {owner}
        return result

    paths = defaultdict(list)
    for owner in sorted(bases.keys() - hidden):
        for field, origins in members(owner).items():
            # A diamond may reach the same declaration twice. Distinct
            # declarations with the same name make the expression ambiguous.
            if len(origins) == 1 and origins <= hidden:
                key = next(iter(origins)), field
                paths[key].append(owner.replace('/', '.').replace('$', '.'))
    for row in rows:
        if 'value' not in row:
            continue
        owner = row['id'].split('#')[0]
        if owner not in hidden:
            continue
        qualifiers = paths.get((owner, row['field']))
        if qualifiers:
            row['qualifiers'] = qualifiers
        else:
            for key in ('value', 'type', 'owner', 'field', 'shared'):
                del row[key]


# HotSpot requires a private AccessMode.COUNT during startup. The archive
# loader also calls a TimeUnit stub, so verify its patch from a class digest.
BOOT_DEPENDENCIES = {'java/lang/invoke/VarHandle$AccessMode'}
ISOLATED_ENUMS = {'java/util/concurrent/TimeUnit'}


def enum_module(owner):
    if owner.startswith('java/awt/'):
        return 'java.desktop'
    if owner.startswith('java/sql/'):
        return 'java.sql'
    return 'java.base'


def write_modules(jar, rows, directory):
    """Only supply the exact enum class files to a disposable reference JVM."""
    with zipfile.ZipFile(jar) as archive:
        for row in rows:
            if row.get('member') == 'values' and row['id'].startswith('java/'):
                owner = row['id'].partition('#')[0]
                entry = owner + '.class'
                group = 'isolated' if owner in ISOLATED_ENUMS else 'regular'
                target = directory / group / enum_module(owner) / entry
                target.parent.mkdir(exist_ok=True, parents=True)
                target.write_bytes(archive.read(entry))


def inventory(jar):
    # The JDK list identifies shared fields by name and type only. Values and
    # descriptors (including nested owners) come from the pinned Android jar.
    candidates = set(SHARED.read_text().splitlines())
    rows = []
    bases, declared, hidden = {}, {}, set()
    with zipfile.ZipFile(jar) as archive:
        for entry in sorted(archive.namelist()):
            if not entry.endswith('.class') or entry.startswith('META-INF/') or entry == 'module-info.class':
                continue
            # SdkProbeLoader loads platform classes directly from the pinned jar.
            # The JVM forbids defining classes in java.* from this loader.
            info = {}
            data = archive.read(entry)
            access, owner, fields, methods = run.parse_class(data, entry, True, info)
            if not owner.startswith('java/'):
                bases[owner] = info.pop('bases')
                declared[owner] = [name.decode('ascii') for _, name, _, _ in fields]
                if info.get('binary_only') or not run.visible(access):
                    hidden.add(owner)
            if not run.visible(access):
                continue
            source_owner = owner.replace('/', '.').replace('$', '.')
            enum = access & 0x4000 and owner not in hidden and owner not in BOOT_DEPENDENCIES
            if owner.startswith('java/'):
                # Bootstrap classes require separate module-origin checks. Only
                # enum modifiers belong to the alternate enum profile here.
                info = {'enum_modifiers': info['modifiers']} if enum else {}
            rows.append(dict(id=owner, name=source_owner, kind='type', **info))
            patch = (dict(module=enum_module(owner), sdk_sha256=sha256(data).hexdigest())
                     if owner in ISOLATED_ENUMS else {})
            enum_type = f'L{owner};'.encode('ascii')
            enum_names = []
            for flags, name, descriptor, value in fields:
                if not run.visible(flags):
                    continue
                field = name.decode('ascii')
                row = dict(id=f'{owner}#{field}:{descriptor.decode("ascii")}',
                           name=f'{source_owner}.{field}', kind='field')
                if enum and flags & 0x4019 == 0x4019 and descriptor == enum_type:
                    row.update(owner=source_owner, field=field, enum_index=len(enum_names), **patch)
                    enum_names.append(field)
                if descriptor in TYPES and flags & 0x18 == 0x18 and value is not None:
                    # visible() already excludes private and package-private members.
                    if flags & run.ACC_PROTECTED:
                        row['access_package'] = owner.rpartition('/')[0].replace('/', '.')
                    kind = TYPES[descriptor]
                    # Carry all 64 bits through JSON to the probe generator. Never
                    # round-trip a wide constant through a binary64 number.
                    if kind == 'long' and abs(value) >= 2**53:
                        value = str(value)
                    shared = kind + '\t' + row['name'] in candidates
                    if isinstance(value, float) and not math.isfinite(value):
                        value = 'NaN' if math.isnan(value) else ('-Infinity' if value < 0 else 'Infinity')
                    elif descriptor == b'Z':
                        value = bool(value)
                    row.update(owner=source_owner, field=field, value=value, type=kind,
                               shared=shared)
                rows.append(row)
            for flags, name, descriptor in methods:
                if name == b'<clinit>' or not run.visible(flags) or flags & run.ACC_BRIDGE:
                    continue
                member = name.decode('ascii')
                row = dict(id=f'{owner}#{member}{descriptor.decode("ascii")}',
                           name=f'{source_owner}.{member}{descriptor.decode("ascii")}',
                           kind='constructor' if name == b'<init>' else 'method')
                if (enum and flags & 9 == 9 and (name, descriptor) in (
                        (b'values', b'()[' + enum_type),
                        (b'valueOf', b'(Ljava/lang/String;)' + enum_type))):
                    row.update(owner=source_owner, member=member, enum_names=enum_names, **patch)
                rows.append(row)
    inherited_constants(rows, bases, declared, hidden)
    return rows


def supported(rows):
    fields = (dict(row, owner=owner) for row in rows if 'value' in row and not row['shared']
              for owner in row.get('qualifiers', [row['owner']]))
    # Keep protected, wide and inherited records after the direct constants
    # to avoid moving every subsequent offset when adding a new group.
    return sorted(fields, key=lambda row: ('access_package' in row, wide_long(row), 'qualifiers' in row,
                                           f"{row['owner']}#{row['field']}"))


def wide_long(row):
    return row['type'] == 'long' and isinstance(row['value'], str)


def literal(row):
    if wide_long(row):
        # The frontend lowers SDK expressions directly. Unlike Java source
        # number tokens these values never pass through the numeric lexer.
        return f"{int(row['value'])}n"
    if row['type'] in ('float', 'double') and isinstance(row['value'], str):
        return {'NaN': '0.0/0.0', 'Infinity': '1.0/0.0', '-Infinity': '-1.0/0.0'}[row['value']]
    return json.dumps(row['value'], ensure_ascii=True, allow_nan=False)


def generate_enums(rows, pin):
    lines = ['/* Generated by tests/coverage/android/constants.py from android.jar.',
             f' * SHA-256 {pin["sha256"]} */', 'static const char *const android_enums[] = {']
    for row in sorted((r for r in rows if r.get('member') == 'values'), key=lambda r: r['owner']):
        lines.append('  "%s\\000" "%s",' % (row['owner'], ','.join(row['enum_names'])))
    lines.extend(['};', ''])
    return '\n'.join(lines)


def generate_types(rows, pin):
    lines = ['/* Generated by tests/coverage/android/constants.py from android.jar.',
             f' * SHA-256 {pin["sha256"]} */', 'static const SdkType android_types[] = {']
    names = set()
    types = [dict(row, modifiers=row['enum_modifiers']) if 'enum_modifiers' in row else row
             for row in rows if 'modifiers' in row or 'enum_modifiers' in row]
    for row in sorted(types, key=lambda r: r['name']):
        # Shared javax and XML literals are handled by the Java type table.
        if row['name'].startswith(('javax.', 'org.xml.', 'org.w3c.')) and not row['name'].startswith('javax.microedition.'):
            continue
        if row['name'] in names:
            raise ValueError(f'Duplicate canonical SDK name: {row["name"]}')
        if row.get('binary_only', False) != (not row['modifiers'] & run.ACC_PUBLIC):
            raise ValueError(f'Unsupported SDK enclosing class visibility: {row["name"]}')
        names.add(row['name'])
        binary = row['id'].replace('/', '.')
        lines.append('  {"%s", "%s", %d},' % (row['name'], binary, row['modifiers']))
    lines.extend(['};', ''])
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--inventory', type=Path)
    parser.add_argument('--enum-modules', type=Path)
    args = parser.parse_args()
    pin = run.load_pin()
    jar = run.resolve_jar(pin)
    run.verify(jar, pin)
    rows = inventory(jar)
    if args.enum_modules:
        write_modules(jar, rows, args.enum_modules)
    if args.inventory:
        args.inventory.write_text(json.dumps(dict(pin=pin, jar=str(jar), rows=rows), ensure_ascii=True))
        return
    runpy.run_path(str(GENERATOR))['update'](rows, supported, literal, args.check)
    # clang-format is part of the checked-in generated representation.
    cache_home = Path(os.environ.get('XDG_CACHE_HOME', ''))
    if not cache_home.is_absolute():
        cache_home = Path.home() / '.cache'
    formatter = os.environ.get('CLANG_FORMAT') or str(cache_home / 'ziran/format-tools/bin/clang-format')
    if not Path(formatter).is_file():
        formatter = shutil.which('clang-format-19')
    if not formatter:
        raise SystemExit('Install clang-format 19 (see tools/format.py)')
    for path, source in [(TYPE_HEADER, generate_types(rows, pin)),
                         (ENUM_HEADER, generate_enums(rows, pin))]:
        formatted = subprocess.check_output([formatter, '--assume-filename=' + str(path)],
                                            input=source.encode()).decode()
        if args.check:
            if path.read_text() != formatted:
                raise SystemExit(f'{path.name} differs from pinned SDK; regenerate constants.py')
        elif not path.exists() or path.read_text() != formatted:
            path.write_text(formatted)
    print(f'{len(supported(rows))} Android constant expressions and '
          f'{sum("modifiers" in r for r in rows)} platform classes')


if __name__ == '__main__':
    main()
