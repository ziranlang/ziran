"""Read Android's Unicode block objects through their pinned public field descriptors."""
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile
import json

import reference
from reference import sdk, linkage

BLOCK = 'java/lang/Character$UnicodeBlock'
SUBSET = 'java/lang/Character$Subset'
ICU = 'android/icu/lang/UCharacter$UnicodeBlock'
METHODS = [SUBSET + '#toString()Ljava/lang/String;', SUBSET + '#equals(Ljava/lang/Object;)Z', ICU + '#getID()I']


def fields(data, target):
    info = {}
    _, owner, table, _ = sdk.parse_class(data, target + '.class', type_info=info)
    if info['bases'][:1] != [SUBSET]:
        raise ValueError('Unexpected Unicode block superclass')
    if owner != target:
        raise ValueError('Unexpected block class')
    return {name.decode() for access, name, desc in table
            if access & 0x19 == 0x19 and desc == ('L' + target + ';').encode()}


def field_id(owner, name):
    return linkage.symbol(owner, name, 'L' + owner + ';', True)


def icu_source(archive, directory):
    lines = archive.read('src/android/icu/lang/UCharacter.java').decode().splitlines(keepends=True)
    # Keep the block declarations, static initialization, ID accessor and constructor.
    # Lookup by code point and name requires native ICU property data.
    body = ''.join(line for line in lines[186:2563] + lines[2630:2659]
                   if not line.strip().startswith('@android.annotation.FlaggedApi('))
    source = directory / 'UCharacter.java'
    source.write_text('package android.icu.lang; public final class UCharacter {\n' + body + '}\n')
    return source


def fixtures(directory, classes, patch, platform):
    probes = {}
    java = 'java.lang.Character.UnicodeBlock.'
    icu = 'android.icu.lang.UCharacter.UnicodeBlock.'
    for owner, prefix, label, origin in [(BLOCK, java, 'Blocks', patch), (ICU, icu, 'IcuBlocks', classes)]:
        entry = owner + '.class'
        public = fields(platform.read(entry), owner)
        if not public or not public <= fields((origin / entry).read_bytes(), owner):
            raise ValueError('Missing Android block declarations')
        selected = sorted(public)
        for start in range(0, len(selected), 96):
            name = f'{label}{start}'
            group = selected[start:start + 96]
            body = []
            for field in group:
                value = prefix + field
                expression = value + '.toString()'
                if owner == ICU:
                    expression += ' + "/" + ' + value + '.getID()'
                body.append(f'System.out.println({expression});')
            probes[name] = ([field_id(owner, field) for field in group], body)
    for owner, origin in [(SUBSET, patch), (ICU, classes)]:
        entry = owner + '.class'
        for data in (platform.read(entry), (origin / entry).read_bytes()):
            methods = {linkage.symbol(owner, name.decode(), desc.decode(), False)
                       for flags, name, desc in sdk.parse_class(data, entry)[3] if flags & sdk.ACC_PUBLIC and (owner != SUBSET or flags & 0x0010)}
            if any(key not in methods for key in METHODS if key.startswith(owner + '#')):
                raise ValueError('Missing Android block method')
    probes['BlockMethods'] = (METHODS, [
        f'System.out.println({java}TODHRI.toString());',
        f'System.out.println({icu}PRIVATE_USE.equals({icu}PRIVATE_USE_AREA)'
        f' + "/" + {icu}CYRILLIC_SUPPLEMENT.equals({icu}CYRILLIC_SUPPLEMENTARY));',
        f'System.out.println({icu}INVALID_CODE.getID());'])
    for name, (_, body) in probes.items():
        (directory / (name + '.java')).write_text(
            f'public class {name} {{ public static void main(String[] args) {{\n' + '\n'.join(body) + '\n}}\n')
    return {name: dict(ids=ids) for name, (ids, _) in probes.items()}


def build(directory):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(reference.ARCHIVE) != reference.SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    patch = directory / 'patch'
    classes = directory / 'classes'
    source = directory / 'src/java/lang/Character.java'
    source.parent.mkdir(parents=True)
    classes.mkdir()
    with ZipFile(reference.ARCHIVE) as archive:
        lines = archive.read('src/java/lang/Character.java').decode().splitlines(keepends=True)
        subprocess.run(['javac', '-d', classes, icu_source(archive, directory)], check=True)
    # Compile both complete nested classes. The shell supplies the outer declarations
    # needed by javac. The VM must retain its own bootstrap Character class.
    source.write_text('package java.lang; import java.util.*; public final class Character {\n' +
                      ''.join(lines[624:625] + lines[670:4605] + lines[9394:9400]) + '}\n')
    subprocess.run(['javac', '--patch-module', 'java.base=' + str(directory / 'src'),
                    '-d', patch, source], check=True)
    (patch / 'java/lang/Character.class').unlink()
    if {p.relative_to(patch).as_posix() for p in patch.rglob('*.class')} != {
            BLOCK + '.class', SUBSET + '.class'}:
        raise ValueError('Unexpected bootstrap patch')
    with ZipFile(jar) as platform:
        probes = fixtures(directory, classes, patch, platform)
    subprocess.run(['javac', '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    '-classpath', jar, '-d', classes, *(directory / (n + '.java') for n in probes)], check=True)
    for name, probe in probes.items():
        refs = list(linkage.references((classes / (name + '.class')).read_bytes()))
        if name == 'BlockMethods':
            # javac records the concrete field type. Both classes directly extend
            # Subset and its two final methods cannot be overridden.
            calls = {linkage.symbol(*ref) for ref in refs}
            expected = {METHODS[0].replace(SUBSET, BLOCK), METHODS[1].replace(SUBSET, ICU), METHODS[2]}
            if not expected <= calls:
                raise ValueError('Missing direct block method reference')
        elif {linkage.symbol(*ref) for ref in refs if ref[0] in (BLOCK, ICU) and ref[3]} != set(probe['ids']):
            raise ValueError('Block field references differ from SDK probe')
        log = directory / (name + '.log')
        output = subprocess.check_output(['java', '--patch-module', 'java.base=' + str(patch),
                                          f'-Xlog:class+load=info:file={log}', '-cp', classes, name],
                                         timeout=30).decode()
        loaded = log.read_text().splitlines()
        owners = {SUBSET: str(patch)}
        if not name.startswith('IcuBlocks'):
            owners[BLOCK] = str(patch)
        if not name.startswith('Blocks'):
            owners[ICU] = 'file:' + str(classes) + '/'
        for owner, location in owners.items():
            origin = ' ' + owner.replace('/', '.') + ' source: ' + location
            if not any(line.endswith(origin) for line in loaded):
                raise ValueError(f'Missing Android class origin for {owner}')
        if len(output.splitlines()) != len(probe['ids']):
            raise ValueError('Wrong number of block results')
        probe['output'] = output
    return dict(source_sha256=reference.SHA256, sdk_sha256=pin['sha256'], probes=probes, modules=['java.base'])


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve())))
