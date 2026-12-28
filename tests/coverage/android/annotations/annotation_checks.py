"""Validate the actual invocation descriptors and results for each annotation probe."""

from collections import Counter
from pathlib import Path
import re
import subprocess
import sys
import zipfile
from urllib.parse import unquote, urlsplit

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import run


def expected_calls(jar, owners, counts, total):
    calls = Counter()
    with zipfile.ZipFile(jar) as archive:
        for nested in owners:
            entry = nested + '.class'
            flags, owner, _, methods = run.parse_class(archive.read(entry), entry)
            if not flags & 0x2000 or not flags & run.ACC_PUBLIC:
                raise ValueError(f'Expected a public annotation: {owner}')
            for access, name, descriptor in methods:
                if not access & run.ACC_PUBLIC or not access & 0x0400:
                    continue
                key = owner + '#' + name.decode('ascii')
                calls[key + descriptor.decode('ascii')] = counts.get(key, 2)
    if len(calls) != total:
        raise ValueError('Unexpected annotation surface')
    return calls


def compile_probe(root, jar, loader, probe, expected):
    javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx128m', '-d', root]
    subprocess.run([*javac, '--release', '21', loader], check=True)
    subprocess.run([*javac, '-source', '8', '-target', '8', '-Xlint:-options', '-bootclasspath', jar,
                    HERE / (probe + '.java')], check=True)
    check_calls(root, probe, 'main', expected)


def check_calls(root, probe, method_name, expected):
    code = subprocess.check_output(['javap', '-J-XX:ActiveProcessorCount=1', '-J-Xmx96m',
                                    '-c', '-classpath', root, probe], text=True, cwd=root)
    calls = Counter()
    body = code.partition(f'public static void {method_name}(')[2].partition('\n\n')[0]
    for line in body.splitlines():
        if 'invokeinterface' in line:
            m = re.search(r'// InterfaceMethod ([^ ]+)\.([^.:]+):([^ ]+)$', line)
            if not m:
                raise ValueError('Unrecognized interface call: ' + line)
            owner, method, desc = m.groups()
            calls[owner + '#' + method + desc] += 1
    if calls != expected:
        raise ValueError(f'Missing calls {expected - calls}, unexpected calls {calls - expected}')


def execute(root, command, probe, expected):
    result = subprocess.check_output(command, text=True, cwd=root, timeout=15)
    if result != 'true\n' * len(expected):
        raise ValueError(f'Unexpected {probe} annotation results: ' + result)


def check_origins(stream, origins):
    wanted = {key.replace('/', '.'): path.resolve() for key, path in origins.items()}
    loaded = set()
    for line in stream:
        name, _, source = line.rstrip().partition(' source: ')
        if name not in wanted:
            continue
        uri = urlsplit(source)
        if uri.scheme == 'file' and not (uri.netloc or uri.query or uri.fragment):
            path = Path(unquote(uri.path))
        elif source.startswith('/') and wanted[name].is_dir():
            # HotSpot reports boot module patches as plain directory paths.
            path = Path(source)
        else:
            raise ValueError(f'Invalid SDK origin for {name}: {source}')
        if not path.is_absolute() or path.resolve() != wanted[name]:
            raise ValueError(f'Wrong SDK origin for {name}: {source}')
        loaded.add(name)
    if loaded != wanted.keys():
        raise ValueError(f'Missing SDK origins: {wanted.keys() - loaded}')
