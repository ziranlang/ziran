"""Compile Android's integral wrappers independently of the JVM bootstrap classes."""
import json
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZipFile

import libcore
import reference
from reference import sdk

TYPES = ['Byte', 'Short', 'Integer', 'Long', 'Boolean']
OWNERS = ['java/lang/' + name for name in TYPES]
RENAME = re.compile(r'"(?:[^"\\]|\\.)*"|\b(' + '|'.join(TYPES) + r')\b')


def relocate(text):
    return RENAME.sub(lambda m: 'Android' + m[1] if m[1] else m[0], text)


def implementation(archive, name):
    text = archive.read('src/java/lang/' + name + '.java').decode()
    # ConstantDesc is sealed to the VM's actual bootstrap classes.
    text = text.replace(', Constable, ConstantDesc', '').replace(', Constable', '')
    for method in ('describeConstable', 'resolveConstantDesc'):
        text = re.sub(r'(?:    @Override\n)?    public [^\n]+ ' + method + r'\([^)]*\) \{.*?\n    \}', '', text, flags=re.S)
    # Make javac's implicit boxing/unboxing explicit for relocated classes.
    if name in ('Integer', 'Long'):
        start = text.index('public static ' + name + ' decode(')
        end = text.index('\n    }', start)
        text = text[:start] + text[start:end].replace('return result;', 'return valueOf(result);') + text[end:]
    if name in ('Byte', 'Short'):
        text = text.replace('int i = Integer.decode(nm);', 'int i = Integer.decode(nm).intValue();')
    return relocate(text)


def compile_patch(directory, jar):
    src = directory / 'src'
    patch = directory / 'patch'
    root = src / 'java/lang'
    root.mkdir(parents=True)
    with ZipFile(reference.ARCHIVE) as archive:
        files = [archive.extract('src/' + name + '.java', directory)
                 for name in ['libcore/util/HexEncoding', 'android/annotation/SystemApi']]
        for name in TYPES:
            file = root / ('Android' + name + '.java')
            file.write_text(implementation(archive, name))
            files.append(file)
    subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx256m', '--patch-module',
                    'java.base=' + str(src), '-d', patch, *files], check=True)
    ids = {}
    with ZipFile(jar) as platform:
        for owner in OWNERS:
            entry = owner + '.class'
            actual = relocate(entry)
            api = libcore.declarations(platform.read(entry), entry)
            bodies = libcore.declarations((patch / actual).read_bytes(), actual)
            for method, desc in api:
                if (method, relocate(desc)) in bodies:
                    ids[libcore.signature(owner, method, desc)] = owner + '#' + method + desc
    return ids


def batches(ids, cases):
    selected = [(ids[t['api']], t) for t in cases if t.get('batch') and t.get('api') in ids]
    if not selected or len({key for key, _ in selected}) != len(selected):
        raise ValueError('Empty or duplicate wrapper fixtures')
    probes = {}
    for start in range(0, len(selected), 80):
        group = selected[start:start + 80]
        name = f'Boxed{start}'
        lines = ['{ ' + t.get('setup', '') + ' System.out.println(' + t['expression'] + '); }' for _, t in group]
        if any('\n' in line or '\r' in line for line in lines):
            raise ValueError('Expected one wrapper observation per line')
        source = f'public class {name} {{ public static void main(String[] args) {{\n'
        source += '\n'.join(lines) + '\n}}\n'
        probes[name] = dict(ids=[key for key, _ in group], source=source)
    return probes


def build(directory, cases):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(reference.ARCHIVE) != reference.SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    probes = batches(compile_patch(directory, jar), cases)
    modules = ['--patch-module', 'java.base=' + str(directory / 'patch')]
    module = directory / 'module-info.java'
    module.write_text('module java.base { }')
    sdk_flags = ['--system', 'none', '-XDstringConcat=inline', '--patch-module', 'java.base=' + str(jar), module]
    for name, probe in probes.items():
        source = probe.pop('source')
        (directory / (name + '.java')).write_text(source)
    for folder, flags in [('sdk', sdk_flags), ('classes', modules)]:
        target = directory / folder
        files = []
        for name in probes:
            source = directory / (name + '.java')
            if folder == 'classes':
                path = directory / 'reference' / source.name
                path.parent.mkdir(exist_ok=True)
                path.write_text(relocate(source.read_text()))
                source = path
            files.append(source)
        subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx192m', '-Xlint:none', '-g:lines',
                        *flags, '-d', target, *files], check=True)
        code = subprocess.check_output(['javap', '-J-XX:ActiveProcessorCount=1', '-c', '-l', '-classpath',
                                        target, *probes], text=True)
        for name, probe in probes.items():
            body = code.split('public class ' + name + ' {')[1].split('public class ')[0]
            keys = probe['ids']
            libcore.verify_calls(body, list(map(relocate, keys)) if folder == 'classes' else keys)
    for name, probe in probes.items():
        log = directory / (name + '.log')
        result = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', *modules,
                                          f'-Xlog:class+load=info:file={log}', '-cp', directory / 'classes', name],
                                         timeout=30, text=True)
        loaded = log.read_text().splitlines()
        for owner in {key.split('#')[0] for key in probe['ids']}:
            origin = ' ' + relocate(owner).replace('/', '.') + ' source: ' + str(directory / 'patch')
            if not any(line.endswith(origin) for line in loaded):
                raise ValueError('Unexpected Android wrapper origin ' + owner)
        if len(result.splitlines()) != len(probe['ids']):
            raise ValueError('Incorrect Android wrapper results')
        probe['output'] = result
    return dict(source_sha256=reference.SHA256, sdk_sha256=pin['sha256'], probes=probes, modules=['java.base'])


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve(), json.load(sys.stdin))))
