"""Execute additional SDK interface contracts on the pinned reference JVM."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

import generate as g

ITERABLE = 'java/lang/Iterable'


def specialize(owner, method):
    name, descriptor, args, result = method
    if descriptor is None:
        if owner == 'android/content/EntityIterator' and name == 'next':
            result = 'Landroid/content/Entity;'
        if owner == 'java/util/concurrent/Delayed' and name == 'compareTo':
            args = ['Ljava/util/concurrent/Delayed;']
        if owner in ('java/util/stream/DoubleStream', 'java/util/stream/IntStream',
                     'java/util/stream/LongStream') and result == 'Ljava/util/stream/BaseStream;':
            result = 'L' + owner + ';'
    return name, descriptor, args, result


def contracts(types):
    current = {key for group in g.interface_sets(types) for key, _ in group}
    for prefix, packages in [('Android', 'android/'), ('Shared', ('org/', 'javax/')), ('Java', 'java/')]:
        candidates = {k: t for k, t in types.items() if k.startswith(packages) and k not in current
                      and k not in g.EXTRA and not k.startswith('java/util/function/')}
        signatures = g.signatures_for(candidates, prefix != 'Android', parents=types, expanded=True)
        selected = []
        for owner, methods in sorted(signatures.items()):
            if prefix == 'Java' and not g.java_types.module_for(owner):
                continue
            # Raw chrono interfaces erase Comparable's parameter to Object.
            if owner in ('java/time/chrono/ChronoLocalDateTime', 'java/time/chrono/ChronoZonedDateTime'):
                methods = [('compareTo', None, ['A'], 'I'), *methods]
            selected.append((owner, [specialize(owner, m) for m in methods]))
        yield prefix, selected
        if prefix == 'Java':
            yield 'Iterable', [(ITERABLE, signatures[ITERABLE])]


def check_calls(root, probes):
    # Inspect the actual invocation instructions. A source-level call can be
    # redirected to another overload, a bridge or java.lang.Object by javac.
    names = [p['name'] for p in probes]
    if not names or len(names) != len(set(names)) or any(not p['ids'] for p in probes):
        raise ValueError('Empty or duplicate SDK callback batch')
    cmd = ['javap', '-J-XX:ActiveProcessorCount=1', '-J-Xmx128m', '-c', '-classpath', root, *names]
    calls = {}
    main = False
    with subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True, cwd=root) as proc:
        for line in proc.stdout:
            if line.startswith('public class '):
                name = line.split()[2]
                calls[name] = []
                main = False
            elif re.match(r'^  \S', line):
                # A later method can contain the right call but never execute.
                main = line.startswith('  public static void main(java.lang.String[])')
            elif main and 'invokeinterface' in line:
                match = re.search(r'// InterfaceMethod ([^ ]+)\.([^.:]+):([^ ]+)$', line.rstrip())
                if not match:
                    raise ValueError('Unknown javap instruction ' + line)
                owner, method, desc = match.groups()
                calls[name].append(owner + '#' + method + desc)
    if proc.returncode:
        raise ValueError('Cannot disassemble SDK probes')
    for probe in probes:
        check_order(probe['ids'], calls[probe['name']])


def check_order(ids, calls):
    # Inherited calls have no separate ID. A live action follows its null
    # call immediately and must resolve to the same method.
    declared = set(ids)
    expected = []
    for key in ids:
        expected.append(key)
        params = key.partition('(')[2].partition(')')[0]
        if any(t in params for t in g.FUNCTIONS):
            expected.append(key)
    observed = [key for key in calls if key in declared]
    if len(declared) != len(ids) or observed != expected:
        raise ValueError('SDK interface invocation order or descriptor mismatch')


def verify(root):
    pin = g.run.load_pin()
    jar = g.run.resolve_jar(pin)
    g.run.verify(jar, pin)
    types = g.read_types(jar)
    probes = []
    for prefix, group in contracts(types):
        batches = g.batches(group, prefix + 'Dispatch', types=types, qualified=True)
        count = sum(len(b['ids']) for b in batches)
        print(prefix, len(group), 'interfaces,', count, 'methods,', len(batches), 'batches')
        probes.extend(batches)
        if prefix == 'Java':
            sdk, rows = g.java_types.prepare(root, g.java_dependencies(group, types))
            if sdk != jar:
                raise ValueError('Different Java callback reference')
            by_id = {row['id']: row for row in rows}
    ids = [key for probe in probes for key in probe['ids']]
    if len(set(ids)) != len(ids):
        raise ValueError('Duplicate SDK dispatch method')
    sdk, iterable = g.java_types.prepare(root, [ITERABLE], isolated=True)
    if sdk != jar:
        raise ValueError('Different Iterable reference')
    paths = []
    for probe in probes:
        file = root / (probe['name'] + '.java')
        file.write_text(probe['source'])
        paths.append(file)
    javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx192m', '-d', root]
    subprocess.run([*javac, '--release', '21', g.HERE.parent / 'SdkProbeLoader.java',
                    g.java_types.HERE / 'JavaTypeLoader.java'], check=True)
    subprocess.run([*javac, '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    *paths], check=True)
    check_calls(root, probes)
    for probe in probes:
        name = probe['name']
        if name.startswith('Java'):
            owners = dict.fromkeys(key.partition('#')[0] for key in probe['ids'])
            cmd = g.java_types.reference(root, jar, [by_id[k] for k in owners], name)
        elif name.startswith('Iterable'):
            cmd = g.java_types.reference(root, jar, iterable, name)
        else:
            cmd = ['java', '-cp', root, 'SdkProbeLoader', jar, root, name]
        cmd[1:1] = ['-XX:ActiveProcessorCount=1', '-Xmx96m', '-XX:-CreateCoredumpOnCrash']
        result = subprocess.run(cmd, text=True, capture_output=True, timeout=15, cwd=root)
        if result.returncode or result.stdout != 'true\n' * len(probe['ids']):
            raise ValueError(f'{name}: {result.stderr[:800]} {result.stdout[:120]}')
    g.run.verify(jar, pin)
    print(len(ids), 'SDK dispatch methods passed on the reference JVM')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check-classes', type=Path, help='Verify compiled batches against a JSON list on stdin')
    args = parser.parse_args()
    if args.check_classes:
        check_calls(args.check_classes.resolve(), json.load(sys.stdin))
    else:
        with tempfile.TemporaryDirectory(prefix='sdk-dispatch-') as scratch:
            verify(Path(scratch))
