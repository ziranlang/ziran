"""Run straight-line SDK callers with pinned Android source classes, without the stub jar."""
from pathlib import Path
import re
import subprocess
from zipfile import ZipFile

from reference import ARCHIVE, SHA256, linkage, sdk

ROOT = Path(__file__).resolve().parents[4]


def platform_jar():
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(ARCHIVE) != SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android source or SDK pin mismatch')
    return jar


def members(data, owner):
    _, actual, fields, methods = sdk.parse_class(data, owner + '.class')
    if actual != owner:
        raise ValueError('Unexpected Android class ' + actual)
    return {linkage.symbol(owner, name.decode(), desc.decode(), field)
            for field, table in [(True, fields), (False, methods)] for flags, name, desc in table
            if flags & sdk.ACC_PUBLIC and not flags & sdk.ACC_SYNTHETIC}


def check_main(code, ids, allowed):
    body = code.split('public static void main(java.lang.String[]);', 1)[1].split('\n\n', 1)[0]
    ops = re.findall(r'^\s*\d+: (\w+)', body, re.M)
    if (not ops or ops[-1] != 'return' or 'Exception table:' in body or
            any(op.startswith(('if', 'goto', 'jsr')) or op.endswith(('return', 'switch')) or
                op in ('athrow', 'ret') for op in ops[:-1])):
        raise ValueError('Expected straight-line Android caller')
    refs = {linkage.symbol(owner, name.strip('"'), desc, kind == 'Field')
            for kind, owner, name, desc in re.findall(
                r'// (Field|Method) (android/[\w/$]+)\.([^:]+):(\S+)', body)}
    if not set(ids) <= refs <= allowed or body.count('// Method java/io/PrintStream.println:') != len(ids):
        raise ValueError('Incorrect Android main references or observation count')


def build(directory, generate):
    jar = platform_jar()
    with ZipFile(ARCHIVE) as archive, ZipFile(jar) as platform:
        sources, probes = generate(archive, platform)
        ids = [key for probe in probes.values() for key in probe['ids']]
        owners = {key.split('#')[0] for key in ids}
        api = set().union(*(members(platform.read(owner + '.class'), owner) for owner in owners))
        if not ids or len(set(ids)) != len(ids) or not set(ids) <= api:
            raise ValueError('Empty, duplicate or unknown Android member')
    classes = directory / 'classes'
    javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx192m', '-d', classes]
    # Keep Android implementations out of the Java caller source path.
    reference = directory / 'reference-sources'
    reference.mkdir()
    for owner, source in sources.items():
        (reference / (owner.rsplit('/', 1)[1] + '.java')).write_text(source)
    subprocess.run([*javac, *sorted(reference.glob('*.java'))], check=True)
    real = set().union(*(members((classes / (owner + '.class')).read_bytes(), owner) for owner in owners))
    if not set(ids) <= real:
        raise ValueError('Missing pinned Android implementation')
    callers = []
    for name, probe in probes.items():
        path = directory / (name + '.java')
        path.write_text(probe.pop('source'))
        callers.append(path)
    subprocess.run([*javac, '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    '-cp', jar, *callers], check=True)
    code = subprocess.check_output(['javap', '-J-XX:ActiveProcessorCount=1', '-classpath', classes,
                                    '-c', '-p', *probes], text=True)
    for name, probe in probes.items():
        check_main(code.split('public class ' + name + ' {', 1)[1].split('\n}', 1)[0], probe['ids'], set(ids))
        log = directory / (name + '.log')
        output = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', f'-Xlog:class+load=info:file={log}',
                                          '-cp', classes, name], text=True, timeout=20)
        origin = ' source: ' + classes.as_uri().replace('file:///', 'file:/') + '/'
        loaded = {line.removesuffix(origin).split()[-1].replace('.', '/') for line in log.read_text().splitlines()
                  if line.endswith(origin)}
        if not {key.split('#')[0] for key in probe['ids']} <= loaded or len(output.splitlines()) != len(probe['ids']):
            raise ValueError('Incorrect Android class origin or missing output for ' + name)
        probe['output'] = output
    return dict(source_sha256=SHA256, sdk_sha256=sdk.load_pin()['sha256'], probes=probes)
