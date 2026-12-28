"""Read public Android object fields from their source initializers."""
import json
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile

import reference
from reference import linkage, sdk

MODULES = {
    'java.base': ['java/text/AttributedCharacterIterator$Attribute', 'java/text/DateFormat$Field',
                  'java/text/NumberFormat$Field', 'java/text/MessageFormat$Field', 'java/util/jar/Attributes$Name',
                  'java/net/StandardSocketOptions', 'java/security/spec/MGF1ParameterSpec'],
    'java.desktop': ['java/awt/font/TextAttribute'],
    'java.logging': ['java/util/logging/Level'],
    'java.xml': ['javax/xml/datatype/DatatypeConstants'],
}
MODULE = {owner: module for module, owners in MODULES.items() for owner in owners}
# The outer formatters need the Android ICU runtime. Compile only the complete
# nested class, then remove the temporary enclosing class before startup.
NESTED = {'java/text/DateFormat': (896, 1100), 'java/text/NumberFormat': (1270, 1388),
          'java/text/MessageFormat': (1157, 1201)}
MANIFEST = reference.ANDROID.parent / 'java/descriptors.tsv'


def compile_module(archive, root, module, dest):
    files = []
    for owner in MODULES[module]:
        outer = owner.split('$')[0]
        entry = 'src/' + outer + '.java'
        if outer in NESTED:
            path = root / entry
            path.parent.mkdir(parents=True, exist_ok=True)
            start, end = NESTED[outer]
            body = '\n'.join(archive.read(entry).decode().splitlines()[start - 1:end])
            path.write_text('package java.text; import java.util.*; import java.io.InvalidObjectException;\n'
                            'public class ' + path.stem + ' {\n' + body + '\n}\n')
            files.append(path)
        else:
            files.append(archive.extract(entry, root))
    subprocess.run(['javac', '--patch-module', module + '=' + str(root / 'src'), '-d', dest, *files], check=True)
    for outer in NESTED:
        if outer + '$Field' in MODULES[module]:
            (dest / (outer + '.class')).unlink()


def field_ids(inventory):
    names = {line.split('\t')[1] for line in MANIFEST.read_text().splitlines()}
    result = {}
    for key in inventory:
        owner, _, field = key.partition('#')
        if owner in MODULE and ':' in field:
            name = owner.replace('/', '.').replace('$', '.') + '.' + field.split(':')[0]
            if name in names:
                result[name] = key
    return result


def batches(selected):
    names = sorted(selected)
    return {f'ObjectFields{start}': [selected[key] for key in names[start:start + 80]]
            for start in range(0, len(names), 80)}


def declarations(data, owner):
    fields = sdk.parse_class(data, owner + '.class')[2]
    return {linkage.symbol(owner, name.decode(), desc.decode(), True) for flags, name, desc in fields
            if flags & 0x19 == 0x19 and desc.startswith(b'L')}


def build(directory, cases):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(reference.ARCHIVE) != reference.SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    patch = directory / 'patch'
    classes = directory / 'classes'
    modules = []
    public = set()
    with ZipFile(reference.ARCHIVE) as archive, ZipFile(jar) as platform:
        for module, owners in MODULES.items():
            dest = patch / module
            compile_module(archive, directory / module, module, dest)
            modules.extend(['--patch-module', module + '=' + str(dest)])
            for owner in owners:
                entry = owner + '.class'
                fields = declarations(platform.read(entry), owner)
                if not fields <= declarations((dest / entry).read_bytes(), owner):
                    raise ValueError(f'Missing source fields for {owner}')
                public.update(fields)
    selected = field_ids(public)
    expressions = {case['api']: case['expression'] for case in cases if case.get('api') in selected}
    if not selected or expressions.keys() != selected.keys():
        raise ValueError('Incomplete Android field observations')
    probes = {}
    by_id = {key: expressions[field] for field, key in selected.items()}
    for name, group in batches(selected).items():
        source = directory / (name + '.java')
        source.write_text(f'public class {name} {{ public static void main(String[] args) {{\n' +
                          ''.join('System.out.println(' + by_id[key] + ');\n' for key in group) + '}}\n')
        probes[name] = dict(ids=group)
    subprocess.run(['javac', '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    '-classpath', jar, '-d', classes, *(directory / (name + '.java') for name in probes)], check=True)
    for name, probe in probes.items():
        refs = {linkage.symbol(*ref) for ref in linkage.references((classes / (name + '.class')).read_bytes())
                if ref[0] in MODULE and ref[3]}
        if refs != set(probe['ids']):
            raise ValueError(f'Wrong field references in {name}')
        log = directory / (name + '.log')
        output = subprocess.check_output(['java', *modules, f'-Xlog:class+load=info:file={log}',
                                          '-cp', classes, name], timeout=30).decode()
        loaded = log.read_text().splitlines()
        for owner in {key.split('#')[0] for key in refs}:
            origin = ' ' + owner.replace('/', '.') + ' source: ' + str(patch / MODULE[owner])
            if not any(line.endswith(origin) for line in loaded):
                raise ValueError(f'Missing Android class origin for {owner}')
        if len(output.splitlines()) != len(refs):
            raise ValueError(f'Wrong field output count in {name}')
        probe['output'] = output
    return dict(source_sha256=reference.SHA256, sdk_sha256=pin['sha256'], modules=list(MODULES), probes=probes)


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve(), json.load(sys.stdin))))
