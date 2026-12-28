"""Exercise app dispatch through Android interfaces needed during JVM bootstrap."""
import json
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile

import reference
from reference import sdk

sys.path.insert(0, str(reference.ANDROID / 'callbacks'))
import dispatch_reference
import generate as g

OWNERS = ('java/lang/reflect/AnnotatedElement java/nio/file/Path java/util/Collection java/util/Iterator '
          'java/util/List java/util/Map java/util/Set java/util/Spliterator').split()


def declarations(data, owner, *, platform=False):
    flags, name, _, table = sdk.parse_class(data, owner + '.class')
    if name != owner or not flags & 0x0200:
        raise ValueError('Unexpected dispatch interface ' + owner)
    return {owner + '#' + method.decode() + desc.decode() for access, method, desc in table
            if access & sdk.ACC_PUBLIC and not access & (0x0008 | sdk.ACC_BRIDGE | sdk.ACC_SYNTHETIC)
            and (not platform or access & 0x0400)}


def fixtures(platform, patch, jar):
    types = g.read_types(jar)
    selected = {owner: types[owner] for owner in OWNERS}
    signatures = g.signatures_for(selected, True, parents=types, expanded=True)
    probes = []
    for index, owner in enumerate(OWNERS):
        entry = owner + '.class'
        # The stub jar marks some default methods abstract, including Path
        # overloads. Check the source signature and exercise the app override.
        expected = declarations(platform.read(entry), owner, platform=True)
        if not expected or not expected <= declarations((patch / entry).read_bytes(), owner):
            raise ValueError('Missing source declarations for ' + owner)
        probe = g.probe([(owner, signatures[owner])], index, 'Boot')
        if len(probe['ids']) != len(expected) or set(probe['ids']) != expected:
            raise ValueError('Incomplete dispatch for ' + owner)
        probes.append(probe)
    return probes


def build(directory):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(reference.ARCHIVE) != reference.SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    patch = directory / 'patch'
    classes = directory / 'classes'
    with ZipFile(reference.ARCHIVE) as archive, ZipFile(jar) as platform:
        files = [archive.extract('src/' + owner + '.java', directory) for owner in OWNERS + ["libcore/reflect/AnnotatedElements"]]
        subprocess.run(['javac', '--patch-module', 'java.base=' + str(directory / 'src'), '-d', patch, *files], check=True)
        probes = fixtures(platform, patch, jar)
    sources = []
    for probe in probes:
        source = directory / (probe['name'] + '.java')
        source.write_text(probe['source'])
        sources.append(source)
    subprocess.run(['javac', '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    '-classpath', jar, '-d', classes, *sources], check=True)
    dispatch_reference.check_calls(classes, probes)
    cases = {}
    for owner, probe in zip(OWNERS, probes, strict=True):
        name = probe['name']
        log = directory / (name + '.log')
        output = subprocess.check_output(['java', '--patch-module', 'java.base=' + str(patch),
                                          f'-Xlog:class+load=info:file={log}', '-cp', classes, name],
                                         timeout=30).decode()
        origin = ' ' + owner.replace('/', '.') + ' source: ' + str(patch)
        if not any(line.endswith(origin) for line in log.read_text().splitlines()):
            raise ValueError('Unexpected interface origin for ' + owner)
        if output != 'true\n' * len(probe['ids']):
            raise ValueError('Dispatch assertions failed for ' + owner)
        cases[name] = dict(ids=probe['ids'], output=output)
    return dict(source_sha256=reference.SHA256, sdk_sha256=pin['sha256'], modules=['java.base'], probes=cases)


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve())))
