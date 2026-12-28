"""Run the pinned Android ViewDebug annotations on real fields and methods."""

from collections import Counter
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import run

PROBE = 'ViewDebugProbe'
PREFIX = 'android/view/ViewDebug$'
OWNERS = ('CapturedViewProperty', 'ExportedProperty', 'FlagToString', 'IntToString')


def expected_calls(jar):
    calls = Counter()
    with zipfile.ZipFile(jar) as archive:
        for nested in OWNERS:
            entry = PREFIX + nested + '.class'
            flags, owner, _, methods = run.parse_class(archive.read(entry), entry)
            if not flags & 0x2000 or not flags & run.ACC_PUBLIC:
                raise ValueError(f'Expected a public annotation: {owner}')
            for access, name, descriptor in methods:
                if not access & run.ACC_PUBLIC or not access & 0x0400:
                    continue
                # Every element has two readings. The mapping arrays and selected
                # elements are read again after mutation of the returned arrays.
                count = 2
                if nested == 'IntToString':
                    count = 4
                elif name in (b'flagMapping', b'mapping', b'indexMapping', b'mask'):
                    count = 3
                calls[owner + '#' + name.decode('ascii') + descriptor.decode('ascii')] = count
    if len(calls) != 16:
        raise ValueError('Unexpected ViewDebug annotation surface')
    return calls


def verify(root):
    pin = run.load_pin()
    jar = run.resolve_jar(pin)
    run.verify(jar, pin)
    expected = expected_calls(jar)
    javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx128m', '-d', root]
    subprocess.run([*javac, '--release', '21', HERE.parent / 'SdkProbeLoader.java'], check=True)
    subprocess.run([*javac, '-source', '8', '-target', '8', '-Xlint:-options', '-bootclasspath', jar,
                    HERE / (PROBE + '.java')], check=True)
    code = subprocess.check_output(['javap', '-J-XX:ActiveProcessorCount=1', '-J-Xmx96m',
                                    '-c', '-classpath', root, PROBE], text=True, cwd=root)
    calls = Counter()
    for line in code.partition('public static void main(')[2].splitlines():
        if 'invokeinterface' in line:
            m = re.search(r'// InterfaceMethod ([^ ]+)\.([^.:]+):([^ ]+)$', line)
            if not m:
                raise ValueError('Unrecognized interface call: ' + line)
            owner, method, desc = m.groups()
            calls[owner + '#' + method + desc] += 1
    if calls != expected:
        raise ValueError(f'Missing calls {expected - calls}, unexpected calls {calls - expected}')
    result = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-Xmx96m', '-cp', root,
                                      'SdkProbeLoader', jar, root, PROBE], text=True, cwd=root, timeout=15)
    if result != 'true\n' * len(expected):
        raise ValueError('Unexpected ViewDebug annotation results: ' + result)
    run.verify(jar, pin)
    print(len(expected), 'ViewDebug methods passed on the reference JVM,', sum(calls.values()), 'calls')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='sdk-view-debug-') as scratch:
        verify(Path(scratch))
