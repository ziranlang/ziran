"""Run the Android Java arithmetic bodies without replacing the VM's bootstrap Math."""
import json
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZipFile

import libcore
import reference
from reference import sdk

OWNERS = ('java/lang/Math', 'java/lang/StrictMath')
ANNOTATION = 'dalvik/annotation/optimization/CriticalNative'


def relocate(text):
    # Android Math.ceil is native. The host VM calls it before main, so both
    # complete Android classes and their mutual calls need distinct names.
    return re.sub(r'\b(StrictMath|Math)\b', r'Android\1', text)


def compile_patch(directory, jar):
    patch = directory / 'patch'
    src = directory / 'src'
    ids = {}
    with ZipFile(reference.ARCHIVE) as archive, ZipFile(jar) as platform:
        files = [archive.extract('src/' + ANNOTATION + '.java', directory)]
        for owner in OWNERS:
            entry = owner + '.java'
            path = src / relocate(entry)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(relocate(archive.read('src/' + entry).decode()))
            files.append(path)
        subprocess.run(['javac', '--patch-module', 'java.base=' + str(src), '-d', patch, *files], check=True)
        for owner in OWNERS:
            entry = owner + '.class'
            actual = relocate(entry)
            public = libcore.declarations(platform.read(entry), entry)
            bodies = libcore.declarations((patch / actual).read_bytes(), actual)
            for name, desc in public & bodies:
                ids[libcore.signature(owner, name, desc)] = owner + '#' + name + desc
    return ids


def compile_callers(directory, dest, flags, probes, *, relocated=False):
    sources = []
    for name in probes:
        path = directory / (name + '.java')
        if relocated:
            target = directory / 'reference' / path.name
            target.parent.mkdir(exist_ok=True)
            target.write_text(relocate(path.read_text()))
            path = target
        sources.append(path)
    subprocess.run(['javac', '-g:lines', *flags, '-d', dest, *sources], check=True)
    code = subprocess.check_output(['javap', '-c', '-l', '-classpath', dest, *probes]).decode()
    for name, probe in probes.items():
        body = code.split('public class ' + name + ' {')[1].split('public class ')[0]
        keys = probe['ids']
        libcore.verify_calls(body, list(map(relocate, keys)) if relocated else keys)


def build(directory, cases):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(reference.ARCHIVE) != reference.SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    ids = compile_patch(directory, jar)
    selected = [(ids[t['api']], t) for t in cases if t.get('batch') and t.get('api') in ids]
    if not selected or len({key for key, _ in selected}) != len(selected):
        raise ValueError('Empty or duplicate Android arithmetic fixtures')
    probes = {}
    for start in range(0, len(selected), 80):
        group = selected[start:start + 80]
        name = f'Arithmetic{start}'
        lines = ['{ ' + t.get('setup', '') + ' System.out.println(' + t['expression'] + '); }' for _, t in group]
        if any('\n' in line or '\r' in line for line in lines):
            raise ValueError('Expected one arithmetic observation per line')
        source = f'public class {name} {{ public static void main(String[] args) {{\n'
        (directory / (name + '.java')).write_text(source + '\n'.join(lines) + '\n}}\n')
        probes[name] = dict(ids=[key for key, _ in group])
    patch = directory / 'patch'
    classes = directory / 'classes'
    module = ['--patch-module', 'java.base=' + str(patch)]
    compile_callers(directory, directory / 'sdk', ['-source', '8', '-target', '8', '-Xlint:none',
                                                 '-bootclasspath', jar, '-classpath', jar], probes)
    compile_callers(directory, classes, module, probes, relocated=True)
    for name, probe in probes.items():
        log = directory / (name + '.log')
        output = subprocess.check_output(['java', *module, f'-Xlog:class+load=info:file={log}',
                                          '-cp', classes, name], timeout=30).decode()
        loaded = log.read_text().splitlines()
        for owner in {key.split('#')[0] for key in probe['ids']}:
            origin = ' ' + relocate(owner).replace('/', '.') + ' source: ' + str(patch)
            if not any(line.endswith(origin) for line in loaded):
                raise ValueError('Unexpected arithmetic class origin for ' + owner)
        if len(output.splitlines()) != len(probe['ids']):
            raise ValueError('Wrong arithmetic result count')
        probe['output'] = output
    return dict(source_sha256=reference.SHA256, sdk_sha256=pin['sha256'], probes=probes, modules=['java.base'])


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve(), json.load(sys.stdin))))
