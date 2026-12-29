"""Execute additional SDK interface contracts on the pinned reference JVM."""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

import generate as g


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


def check_zx(root, name, expected, profile):
    sdk = g.HEADER.parents[4]
    env = dict(os.environ, ZIRAN_ROOT=str(sdk), ZIRAN_JAVA_ENUM_SDK=profile)
    image = root / (name + '.zx')
    subprocess.run([sdk / 'build/ziran-compile', 'source', root / (name + '.java'), '-o', image],
                   cwd=sdk, env=env, check=True, timeout=60)
    output = subprocess.check_output([sdk / 'build/ziran-run', image], cwd=sdk, env=env,
                                     text=True, timeout=30)
    if output != expected:
        raise ValueError(f'{name}: ZX output differs from the reference JVM')


def verify_sources(root, ids):
    sys.path.insert(0, str(g.HERE.parent / 'aosp'))
    import boot_dispatch
    import xml_dispatch
    for builder in (boot_dispatch, xml_dispatch):
        directory = root / builder.__name__
        directory.mkdir()
        for name, probe in builder.build(directory)['probes'].items():
            check_zx(directory, name, probe['output'], 'android-37.0-source')
            ids.extend(probe['ids'])
    if len(ids) != 1563 or len(set(ids)) != len(ids):
        raise ValueError('Missing or duplicate Android dispatch methods')
    print(len(ids), 'distinct SDK dispatch methods matched ZX and the reference JVM')


def verify(root, *, zx=False, prepare=False):
    classes = root / 'classes' if prepare else root
    if prepare:
        classes.mkdir()
    pin = g.run.load_pin()
    jar = g.run.resolve_jar(pin)
    g.run.verify(jar, pin)
    types = g.read_types(jar)
    probes = []
    for prefix, group in g.additional_sets(types):
        batches = g.batches(group, prefix + 'Dispatch', types=types, qualified=True)
        count = sum(len(b['ids']) for b in batches)
        if not prepare:
            print(prefix, len(group), 'interfaces,', count, 'methods,', len(batches), 'batches')
        probes.extend(batches)
        if prefix == 'Java':
            sdk, rows = g.java_types.prepare(classes, g.java_dependencies(group, types))
            if sdk != jar:
                raise ValueError('Different Java callback reference')
            by_id = {row['id']: row for row in rows}
    ids = [key for probe in probes for key in probe['ids']]
    if len(set(ids)) != len(ids):
        raise ValueError('Duplicate SDK dispatch method')
    sdk, iterable = g.java_types.prepare(classes, [g.ITERABLE], isolated=True)
    if sdk != jar:
        raise ValueError('Different Iterable reference')
    paths = []
    for probe in probes:
        file = root / (probe['name'] + '.java')
        file.write_text(probe['source'])
        paths.append(file)
    javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx192m', '-d', classes]
    subprocess.run([*javac, '--release', '21', g.HERE.parent / 'SdkProbeLoader.java',
                    g.java_types.HERE / 'JavaTypeLoader.java'], check=True)
    subprocess.run([*javac, '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    *paths], check=True)
    check_calls(classes, probes)
    results = {}
    commands = {}
    for probe in probes:
        name = probe['name']
        if name.startswith('Java'):
            owners = dict.fromkeys(key.partition('#')[0] for key in probe['ids'])
            cmd = g.java_types.reference(classes, jar, [by_id[k] for k in owners], name)
        elif name.startswith('Iterable'):
            cmd = g.java_types.reference(classes, jar, iterable, name)
        else:
            cmd = ['java', '-cp', classes, 'SdkProbeLoader', jar, classes, name]
        cmd[1:1] = ['-XX:ActiveProcessorCount=1', '-Xmx96m', '-XX:-CreateCoredumpOnCrash']
        result = subprocess.run(cmd, text=True, capture_output=True, timeout=15, cwd=root)
        if result.returncode or result.stdout != 'true\n' * len(probe['ids']):
            raise ValueError(f'{name}: {result.stderr[:800]} {result.stdout[:120]}')
        if prepare:
            results[name] = dict(ids=probe['ids'], output=result.stdout)
            commands[name] = list(map(str, cmd[1:]))
        if zx:
            check_zx(root, name, result.stdout, 'android-37.0')
    g.run.verify(jar, pin)
    if prepare:
        return dict(probes=results, sdk_sha256=pin['sha256'], commands=commands, jar=str(jar))
    print(len(ids), 'SDK dispatch methods passed on the reference JVM')
    if zx:
        verify_sources(root, ids)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--prepare', type=Path, help='Build JVM callers and return their exact arguments for timing')
    mode.add_argument('--check-zx', action='store_true', help='Compare interface and XML dispatch with ZX')
    mode.add_argument('--check-classes', type=Path, help='Verify compiled batches against a JSON list on stdin')
    args = parser.parse_args()
    if args.prepare:
        print(json.dumps(verify(args.prepare.resolve(), prepare=True)))
    elif args.check_classes:
        check_calls(args.check_classes.resolve(), json.load(sys.stdin))
    else:
        with tempfile.TemporaryDirectory(prefix='sdk-dispatch-') as scratch:
            verify(Path(scratch), zx=args.check_zx)
