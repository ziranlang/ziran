"""Exercise abstract SDK declarations through isolated application subclasses."""
import json
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZipFile

from boot_dispatch import g, sdk, reference
from xml_dispatch import check_calls

OWNERS = ['android/' + owner for owner in (
    'content/Context content/pm/PackageManager webkit/WebSettings app/FragmentTransaction '
    'net/http/BidirectionalStream webkit/CookieManager net/http/UrlResponseInfo '
    'webkit/ServiceWorkerWebSettings webkit/WebViewDatabase webkit/ClientCertRequest '
    'app/job/JobScheduler net/http/UploadDataSink text/SegmentFinder webkit/PermissionRequest '
    'hardware/BatteryState speech/tts/UtteranceProgressListener text/ClipboardManager '
    'transition/TransitionPropagation webkit/SafeBrowsingResponse webkit/TracingController '
    'app/FragmentContainer net/http/HeaderBlock').split()]


def contracts(types):
    selected = {owner: types[owner] for owner in OWNERS}
    signatures = g.signatures_for(selected, False, parents=types, expanded=True, abstract_classes=True)
    for owner, (_, parents, table) in selected.items():
        if parents != ['java/lang/Object'] or not any(a & 5 and n == b'<init>' and d == b'()V'
                                                     for a, n, d in table):
            raise ValueError('Expected standalone Android class ' + owner)
    return [(owner, signatures[owner]) for owner in OWNERS]


def erase(text):
    while '<' in text:
        text, count = re.subn(r'<[^<>]*>', '', text)
        if not count:
            raise ValueError('Unmatched generic parameter in ' + text)
    return text


def extract(owner, methods, source):
    # These classes have an implicit or empty constructor. Keep the Android
    # declarations for members present in the SDK. Check the resulting JVM
    # descriptors again after compiling the sources, before executing probes.
    package, name = owner.replace('/', '.').rsplit('.', 1)
    opening = re.search(r'^public abstract class ' + name + r'\s*\{', source, re.M)
    if not opening or 'package ' + package + ';' not in source:
        raise ValueError('Wrong framework owner ' + owner)
    body = [opening[0]]
    ctor = re.search(r'^    (?:public|protected) ' + name + r'\(\)\s*\{\s*\}', source, re.M)
    if ctor:
        body.append(ctor[0])
    elif re.search(r'^    (?:(?:public|protected|private) )?' + name + r'\(', source, re.M):
        raise ValueError('Nonempty Android constructor for ' + owner)
    if name == 'WebSettings':
        for nested in ('LayoutAlgorithm', 'PluginState', 'RenderPriority', 'ZoomDensity'):
            enum = re.search(r'^    public enum ' + nested + r'\s*\{.*?^    \}', source, re.M | re.S)
            body.append(enum[0])
    declarations = {}
    for match in re.finditer(r'^ {4,5}public abstract [^;{}]+;', source, re.M):
        declaration = re.sub(r'@\w[\w.]*(?:\([^()]*\))?\s*', '', match[0])
        declaration = re.sub(r'\s+throws\s+.*?;', ';', declaration, flags=re.S)
        simple = erase(re.sub(r'<T extends (\w+)> T\b', r'\1', declaration))
        parsed = re.fullmatch(r'\s*public abstract\s+(\S+)\s+(\w+)\s*\((.*)\)\s*;', simple, re.S)
        if not parsed:
            continue
        args = [part.strip().split()[-2].replace('...', '[]').split('.')[-1]
                for part in parsed[3].split(',') if part.strip()]
        key = parsed[2], tuple(args), parsed[1].split('.')[-1]
        declarations.setdefault(key, []).append(declaration)
    for method, descriptor, args, result in methods:
        key = method, tuple(map(g.java_type, args)), g.java_type(result)
        choices = declarations.get(key, [])
        if not descriptor or len(choices) != 1:
            raise ValueError((owner, key, [k for k in declarations if k[0] == method]))
        body.append(choices[0])
    text = '\n'.join(body) + '\n}\n'
    imports = [line for line in re.findall(r'^import [\w.]+;', source, re.M)
               if re.search(r'\b' + line.rsplit('.', 1)[1][:-1] + r'\b', text)]
    return 'package ' + package + ';\n' + '\n'.join(imports) + '\n' + text


def fixtures(types):
    probes = []
    for i, (owner, methods) in enumerate(contracts(types)):
        probe = g.probe([(owner, methods)], i, 'Framework', subclass=True)
        expected = {owner + '#' + (name + desc).decode() for flags, name, desc in types[owner][2]
                    if flags & 0x400 and not flags & sdk.ACC_BRIDGE}
        if not expected or len(probe['ids']) != len(expected) or set(probe['ids']) != expected:
            raise ValueError('Incomplete framework dispatch for ' + owner)
        probes.append(probe)
    return probes


def build(directory):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(reference.ARCHIVE) != reference.SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    types = g.read_types(jar)
    probes = fixtures(types)
    classes = directory / 'classes'
    files = []
    with ZipFile(reference.ARCHIVE) as archive:
        for owner, methods in contracts(types):
            path = directory / 'src' / (owner + '.java')
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(extract(owner, methods, archive.read('src/' + owner + '.java').decode()))
            files.append(path)
    callers = []
    for probe in probes:
        source = directory / (probe['name'] + '.java')
        source.write_text(probe['source'])
        callers.append(source)
    javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx192m', '-source', '8', '-target', '8',
             '-Xlint:none', '-bootclasspath', jar, '-cp', jar, '-d', classes]
    subprocess.run([*javac, *files], check=True)
    # Compile the application independently against the pinned public API.
    subprocess.run([*javac, *callers], check=True)
    for path in classes.rglob('*.class'):
        for owner, member, _, _ in reference.linkage.references(path.read_bytes()):
            if owner.startswith('android/') and not (classes / (owner + '.class')).is_file():
                raise ValueError('Unexpected Android member linkage ' + owner + '#' + member)
    results = {}
    for owner, probe in zip(OWNERS, probes, strict=True):
        name = probe['name']
        entry = owner + '.class'
        flags, actual, _, table = sdk.parse_class((classes / entry).read_bytes(), entry)
        declared = {owner + '#' + (n + d).decode() for a, n, d in table if a & 0x401 == 0x401}
        if actual != owner or not flags & 0x400 or set(probe['ids']) != declared:
            raise ValueError('Different source API for ' + owner)
        # Live functional arguments cause a second call after the null case.
        ordered = [key for key in probe["ids"] for _ in
                   range(1 + int(any(t in key.partition(")")[0] for t in g.FUNCTIONS)))]
        check_calls(classes, dict(name=name, ids=ordered), owner)
        log = directory / (name + '.log')
        output = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', f'-Xlog:class+load=info:file={log}',
                                          '-cp', str(classes) + ':' + str(jar), name], text=True, timeout=15)
        origin = ' ' + owner.replace('/', '.') + ' source: ' + classes.as_uri().replace('file:///', 'file:/') + '/'
        if not any(line.endswith(origin) for line in log.read_text().splitlines()):
            raise ValueError('Incorrect framework class origin for ' + owner)
        if output != 'true\n' * len(probe['ids']):
            raise ValueError('Failed framework dispatch for ' + owner)
        results[name] = dict(ids=probe['ids'], output=output)
    return dict(source_sha256=reference.SHA256, sdk_sha256=pin['sha256'], jar=str(jar), probes=results)


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve())))
