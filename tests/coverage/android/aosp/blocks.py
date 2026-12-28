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
PREFIX = 'java.lang.Character.UnicodeBlock.'
DESCRIPTORS = reference.ANDROID.parent / 'java/descriptors.tsv'


def fields(data):
    _, owner, table, _ = sdk.parse_class(data, BLOCK + '.class')
    if owner != BLOCK:
        raise ValueError('Unexpected block class')
    return {name.decode() for access, name, desc in table
            if access & 0x19 == 0x19 and desc == b'Ljava/lang/Character$UnicodeBlock;'}


def names():
    # The Java fixtures supply field names only. Values come from Android initializers.
    return [key[len(PREFIX):] for row in DESCRIPTORS.read_text().splitlines()
            for kind, key in [row.split('\t')] if kind == 'Block' and key.startswith(PREFIX)]


def field_id(name):
    return linkage.symbol(BLOCK, name, 'L' + BLOCK + ';', True)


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
        public = fields(platform.read(BLOCK + '.class'))
    implemented = fields((patch / (BLOCK + '.class')).read_bytes())
    selected = names()
    if not selected or len(set(selected)) != len(selected) or not set(selected) <= public & implemented:
        raise ValueError('Invalid Android Unicode block selection')
    probes = {}
    for start in range(0, len(selected), 96):
        name = f'Blocks{start}'
        group = selected[start:start + 96]
        body = ''.join(f'System.out.println({PREFIX}{field}.toString());\n' for field in group)
        (directory / (name + '.java')).write_text(
            f'public class {name} {{ public static void main(String[] args) {{\n' + body + '}}\n')
        probes[name] = dict(ids=[field_id(field) for field in group])
    subprocess.run(['javac', '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    '-classpath', jar, '-d', classes, *(directory / (n + '.java') for n in probes)], check=True)
    for name, probe in probes.items():
        refs = {linkage.symbol(*ref) for ref in linkage.references((classes / (name + '.class')).read_bytes())
                if ref[0] == BLOCK and ref[3]}
        if refs != set(probe['ids']):
            raise ValueError('Block field references differ from SDK probe')
        log = directory / (name + '.log')
        output = subprocess.check_output(['java', '--patch-module', 'java.base=' + str(patch),
                                          f'-Xlog:class+load=info:file={log}', '-cp', classes, name],
                                         timeout=30).decode()
        loaded = log.read_text().splitlines()
        for owner in (BLOCK, SUBSET):
            origin = ' ' + owner.replace('/', '.') + ' source: ' + str(patch)
            if not any(line.endswith(origin) for line in loaded):
                raise ValueError(f'Missing Android class origin for {owner}')
        if len(output.splitlines()) != len(probe['ids']):
            raise ValueError('Wrong number of block results')
        probe['output'] = output
    return dict(source_sha256=reference.SHA256, sdk_sha256=pin['sha256'], probes=probes, modules=['java.base'])


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve())))
