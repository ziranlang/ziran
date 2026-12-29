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


def check_super(code, body, name, base):
    # Only count a direct, unconditional call through an empty subclass constructor.
    allocate = (rf'\d+: new\s+#\d+\s+// class {re.escape(name)}\s+'
                r'\d+: dup\s+\d+: invokespecial\s+#\d+\s+// Method "<init>":\(\)V\s')
    chain = (rf'public {re.escape(name)}\(\);\s+Code:\s+0: aload_0\s+'
             rf'1: invokespecial\s+#\d+\s+// Method {re.escape(base)}\."<init>":\(\)V\s+'
             r'4: return(?:\n\n|\s*\Z)')
    if not re.search(allocate, body) or not re.search(chain, code):
        raise ValueError('Expected direct superclass construction')
    return linkage.symbol(base, '<init>', '()V', False)


def check_rejected_remove(code, body, owner):
    # The measured main prints this helper's boolean directly. Accept only the
    # exact call, false on normal return and true for UnsupportedOperationException.
    method = (rf'static boolean rejectsRemove\({re.escape(owner.replace("/", "."))}\);\s+Code:\s+'
              rf'0: aload_0\s+1: invokevirtual\s+#\d+\s+// Method {re.escape(owner)}\.remove:\(\)V\s+'
              r'4: iconst_0\s+5: ireturn\s+6: astore_1\s+7: iconst_1\s+8: ireturn\s+'
              r'Exception table:\s+from\s+to\s+target type\s+0\s+5\s+6\s+Class '
              r'java/lang/UnsupportedOperationException\n\n')
    observation = (rf'invokestatic\s+#\d+\s+// Method rejectsRemove:\(L{re.escape(owner)};\)Z\s+'
                   r'\d+: invokevirtual\s+#\d+\s+// Method java/io/PrintStream.println:\(Z\)V')
    if not re.search(method, code) or not re.search(observation, body):
        raise ValueError('Expected observed unsupported remove')
    return linkage.symbol(owner, 'remove', '()V', False)


def check_main(code, ids, allowed, name=None, base=None, rejects_remove=None):
    body = code.split('public static void main(java.lang.String[]);', 1)[1].split('\n\n', 1)[0]
    ops = re.findall(r'^\s*\d+: (\w+)', body, re.M)
    if (not ops or ops[-1] != 'return' or 'Exception table:' in body or
            any(op.startswith(('if', 'goto', 'jsr')) or op.endswith(('return', 'switch')) or
                op in ('athrow', 'ret') for op in ops[:-1])):
        raise ValueError('Expected straight-line Android caller')
    refs = {linkage.symbol(owner, name.strip('"'), desc, kind == 'Field')
            for kind, owner, name, desc in re.findall(
                r'// (Field|Method) (android/[\w/$]+)\.([^:]+):(\S+)', body)}
    if base:
        refs.add(check_super(code, body, name, base))
    if rejects_remove:
        refs.add(check_rejected_remove(code, body, rejects_remove))
    if not set(ids) <= refs <= allowed or body.count('// Method java/io/PrintStream.println:') != len(ids):
        raise ValueError('Incorrect Android main references or observation count')


def build(directory, generate, *, compile_sdk=False, inherited=None):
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
    dependencies = ['-cp', jar] if compile_sdk else []
    subprocess.run([*javac, *dependencies, *sorted(reference.glob('*.java'))], check=True)
    real = set().union(*(members((classes / (owner + '.class')).read_bytes(), owner) for owner in owners))
    # Public SDK methods can be inherited from a package-private source base.
    # Restrict resolution to the declared, locally compiled direct superclass.
    for owner, parent in (inherited or {}).items():
        info = {}
        sdk.parse_class((classes / (owner + '.class')).read_bytes(), owner + '.class', type_info=info)
        if owner not in owners or parent not in sources or info['bases'][:1] != [parent]:
            raise ValueError('Unexpected Android superclass')
        _, actual, _, methods = sdk.parse_class((classes / (parent + '.class')).read_bytes(), parent + '.class')
        if actual != parent:
            raise ValueError('Unexpected Android implementation owner')
        real.update(linkage.symbol(owner, name.decode(), desc.decode(), False)
                    for flags, name, desc in methods if flags & sdk.ACC_PUBLIC and
                    not flags & (sdk.ACC_SYNTHETIC | 0x0008 | 0x0400) and name != b'<init>')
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
        base = probe.pop('base', None)
        parent = ' extends ' + base.replace('/', '.') if base else ''
        body = code.split('public class ' + name + parent + ' {', 1)[1].split('\n}', 1)[0]
        check_main(body, probe['ids'], set(ids), name, base, probe.pop('rejects_remove', None))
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
