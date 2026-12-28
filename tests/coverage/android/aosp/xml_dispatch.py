"""Exercise application overrides of abstract Android XML API methods."""
from pathlib import Path
import json
import re
import subprocess
import sys
from zipfile import ZipFile

from boot_dispatch import g, sdk, reference

OWNERS = ['javax/xml/' + name for name in (
    'datatype/DatatypeFactory datatype/Duration datatype/XMLGregorianCalendar '
    'parsers/DocumentBuilder parsers/SAXParser transform/Transformer transform/TransformerFactory '
    'transform/sax/SAXTransformerFactory validation/Schema validation/SchemaFactory '
    'validation/SchemaFactoryLoader validation/TypeInfoProvider validation/Validator '
    'validation/ValidatorHandler xpath/XPathFactory').split()]


SUPPORT = ['javax/xml/parsers/FilePathToURI', 'javax/xml/datatype/FactoryFinder',
           'javax/xml/validation/SchemaFactoryFinder', 'javax/xml/xpath/XPathFactoryFinder']


def fixtures(types):
    selected = {owner: types[owner] for owner in OWNERS}
    signatures = g.signatures_for(selected, True, parents=types, expanded=True, abstract_classes=True)
    probes = []
    for i, owner in enumerate(OWNERS):
        flags, _, table = selected[owner]
        if not flags & 1 or not any(access & 5 and name == b'<init>' and desc == b'()V'
                                    for access, name, desc in table):
            raise ValueError('No accessible constructor for ' + owner)
        probe = g.probe([(owner, signatures[owner])], i, 'Xml', subclass=True)
        expected = {owner + '#' + (name + desc).decode() for access, name, desc in table
                    if access & 0x400 and not access & sdk.ACC_BRIDGE}
        if not expected or len(probe['ids']) != len(expected) or set(probe['ids']) != expected:
            raise ValueError('Incomplete XML receiver for ' + owner)
        probes.append(probe)
    return probes


def check_calls(classes, probe, owner):
    # Require invokevirtual from the entry point, with the Android superclass
    # as the static receiver. A matching method on the app class is insufficient.
    result = subprocess.check_output(['javap', '-J-XX:ActiveProcessorCount=1', '-c', '-classpath', classes,
                                      probe['name']], text=True)
    calls = []
    active = False
    for line in result.splitlines():
        if re.match(r'^  \S', line):
            active = line.startswith('  public static void main(java.lang.String[])')
        if active and 'invokevirtual' in line:
            match = re.search(r'// Method ([^ ]+)\.([^.:]+):([^ ]+)$', line)
            if match and match[1] == owner:
                calls.append(owner + '#' + match[2] + match[3])
    if not probe['ids'] or [key for key in calls if key in probe['ids']] != probe['ids']:
        raise ValueError('XML dispatch order or descriptor mismatch for ' + owner)


def build(directory):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(reference.ARCHIVE) != reference.SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    patch = directory / 'patch'
    classes = directory / 'classes'
    with ZipFile(reference.ARCHIVE) as archive:
        files = [archive.extract('src/' + owner + '.java', directory) for owner in OWNERS + SUPPORT]
        lines = archive.read('src/libcore/io/IoUtils.java').decode().splitlines(keepends=True)
        helper = directory / 'src/libcore/io/IoUtils.java'
        helper.parent.mkdir(parents=True)
        helper.write_text('package libcore.io; public final class IoUtils {\n' +
                          ''.join(lines[191:201]).replace('@Nullable ', '') + '}\n')
    javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx192m']
    subprocess.run([*javac, '--patch-module', 'java.xml=' + str(directory / 'src'),
                    '-d', patch, *files, helper], check=True)
    probes = fixtures(g.read_types(jar))
    callers = []
    for probe in probes:
        path = directory / (probe['name'] + '.java')
        path.write_text(probe['source'])
        callers.append(path)
    subprocess.run([*javac, '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    '-cp', jar, '-d', classes, *callers], check=True)
    results = {}
    for owner, probe in zip(OWNERS, probes, strict=True):
        name = probe['name']
        entry = owner + '.class'
        flags, actual, _, table = sdk.parse_class((patch / entry).read_bytes(), entry)
        declared = {owner + '#' + (n + d).decode() for a, n, d in table if a & 0x401 == 0x401}
        if actual != owner or not flags & 0x400 or not set(probe['ids']) <= declared:
            raise ValueError('Different Android XML source declarations for ' + owner)
        check_calls(classes, probe, owner)
        log = directory / (name + '.log')
        output = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '--patch-module',
                                          'java.xml=' + str(patch), f'-Xlog:class+load=info:file={log}',
                                          '-cp', classes, name], text=True, timeout=15)
        origin = ' ' + owner.replace('/', '.') + ' source: ' + str(patch)
        if not any(line.endswith(origin) for line in log.read_text().splitlines()):
            raise ValueError('Incorrect XML class origin for ' + owner)
        if output != 'true\n' * len(probe['ids']):
            raise ValueError('Failed XML dispatch for ' + owner)
        results[name] = dict(ids=probe['ids'], output=output)
    return dict(source_sha256=reference.SHA256, sdk_sha256=pin['sha256'], modules=['java.xml'], probes=results)


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve())))
