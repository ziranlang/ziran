#!/usr/bin/env python3
"""Prepare or check Java coverage using existing artifacts, never SDK builds."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'scripts'))
from coverage_validation import verified_sdk_imports

QUERY = '-q --assume-old=ziran-compiler-mode'
ARTIFACTS = {'compiler': 'build/ziran-compile', 'runner': 'build/ziran-run',
             'reader': 'build/zx-reader.wasm'}
ATTEMPT_DIRECTORY = None
# Review the ordered fixture list whenever a new family lands. A count alone
# cannot detect replacement of one signature by another.
CASE_DIGEST = '9dba6ab8453fb175549c498cbce47885866c5b3f01014708e0838712bc7f477b'


def verify_inventory(ids):
    data = json.dumps(ids, ensure_ascii=False, separators=(',', ':')).encode()
    if len(set(ids)) != len(ids) or hashlib.sha256(data).hexdigest() != CASE_DIGEST:
        raise RuntimeError('Java fixture IDs differ from the reviewed inventory')


def digest(file):
    with Path(file).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def canonical(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True,
                                     separators=(',', ':')).encode()).hexdigest()


def save(file, value):
    with file.open('x') as stream:
        json.dump(value, stream, indent=2)
        stream.write('\n')


def command(args, env):
    result = subprocess.run(args, cwd=ROOT, env=env, text=True,
                            capture_output=True, timeout=120)
    return {'command': [str(arg) for arg in args], 'status': result.returncode,
            'stdout': result.stdout, 'stderr': result.stderr}


def snapshot(env):
    capture = command([sys.executable, '-c',
                       "import json,sys; sys.path.insert(0,'scripts'); import site_coverage; print(json.dumps(site_coverage.capture('java')))"], env)
    if capture['status']:
        raise RuntimeError('Cannot capture current Java source inputs: ' + capture['stderr'])
    key = hashlib.sha256(os.fsencode(ROOT)).hexdigest()
    home = Path(env.get('XDG_CACHE_HOME', ''))
    if not home.is_absolute():
        home = Path.home() / '.cache'
    cache = home / 'ziran/projects' / key / 'compiler'
    inputs = {'Makefile', 'tools/compiler-cache.py', 'tools/web/reader.c'}
    base_env = dict(env, MAKEFLAGS='')
    recipe = command(['make', '-snB', '-o', 'ziran-compiler-mode', *ARTIFACTS.values()], base_env)
    recipes = {}
    for invocation in re.findall(r'python3 tools/compiler-cache.py ([^;]+);',
                                 recipe['stdout'].replace('\\\n', ' ')):
        directory, _, *args = shlex.split(invocation)
        split = args.index('--')
        cc, sources = args[:split], args[split + 1:]
        if '--link' in sources:
            sources = sources[:sources.index('--link')]
        tool = Path(shutil.which(cc[0]) or cc[0]).resolve()
        recipes[directory] = [cc, str(tool), tool.stat().st_mtime_ns, sources]
    manifests, mismatches = {}, []
    for name, directory in [('compiler', cache), ('runner', cache / 'runner')]:
        file = directory / 'compiler.json'
        manifest = json.loads(file.read_text())
        if recipes.get(str(directory)) != manifest['config']:
            mismatches.append({'artifact': name, 'reason': 'current recipe differs from cached configuration'})
        archive = directory / 'compiler.a'
        # Retention can remove this build cache after its executable was linked.
        # Record absence honestly; execution provenance is checked independently.
        actual = digest(archive) if archive.is_file() else None
        if actual is not None and actual != manifest['digest']:
            mismatches.append({'artifact': name, 'path': str(archive),
                               'recorded': manifest['digest'], 'actual': actual})
        if set(manifest['units']) != set(manifest['config'][3]):
            mismatches.append({'artifact': name, 'reason': 'translation-unit inventory'})
        dependencies = {}
        for unit, records in manifest['units'].items():
            for path, recorded in records.items():
                inputs.add(path)
                current = digest(path) if Path(path).is_file() else None
                dependencies[path] = current
                if recorded is None or recorded != current:
                    mismatches.append({'artifact': name, 'unit': unit, 'path': path,
                                       'recorded': recorded, 'actual': current})
        tool = Path(manifest['config'][1])
        if tool.stat().st_mtime_ns != manifest['config'][2]:
            mismatches.append({'artifact': name, 'reason': 'host compiler changed'})
        manifests[name] = {'path': str(file), 'sha256': digest(file),
                           'archive_sha256': actual,
                           'recorded_archive_sha256': manifest['digest'],
                           'units': len(manifest['units']),
                           'dependencies': len(dependencies), 'config': manifest['config'],
                           'host_compiler_sha256': digest(tool)}
    rows = [{'path': path, 'sha256': digest(path) if Path(path).is_file() else None}
            for path in sorted(inputs)]
    fixture_paths = {file for file in (ROOT / 'tests/coverage/java').rglob('*')
                     if file.is_file() and '__pycache__' not in file.parts}
    fixture_paths.update(ROOT / name for name in (
        'tests/coverage/freeze.ts', 'tests/coverage/native.ts', 'tests/coverage/portable.ts',
        'src/zx/reader.ts', 'src/zx/format.ts', 'src/platform/web/runtime.ts',
        'package.json', 'package-lock.json'))
    fixtures = [{'path': str(file.relative_to(ROOT)), 'sha256': digest(file)}
                for file in sorted(fixture_paths)]
    tools = {}
    for name in ('node', 'clang'):
        file = Path(shutil.which(name) or name).resolve()
        tools[name] = {'path': str(file), 'sha256': digest(file),
                       'version': command([file, '--version'], env)}
    query = command(['make', '-srq', '-o', 'ziran-compiler-mode', *ARTIFACTS.values()], env)
    build_manifests = {name: {key: value for key, value in record.items()
                             if key != 'archive_sha256'}
                       for name, record in manifests.items()}
    # Archive records prove their dependency bytes, not which executable was linked.
    return {'artifacts': {name: digest(ROOT / path) for name, path in ARTIFACTS.items()},
            'inputs': rows, 'fixture_inputs': fixtures, 'manifests': manifests,
            'mismatches': mismatches,
            'source_capture': json.loads(capture['stdout']),
            'head': command(['git', 'rev-parse', 'HEAD'], env)['stdout'].strip(),
            'tools': tools,
            'recipe': recipe, 'query': query,
            'inputs_sha256': canonical({'inputs': rows, 'manifests': build_manifests,
                                        'recipe': recipe})}


def jdk(env):
    tools = {}
    for name in ('javac', 'java'):
        executable = shutil.which(name, path=env.get('PATH'))
        if not executable:
            raise RuntimeError(f'Missing JDK executable: {name}')
        file = Path(executable).resolve()
        tools[name] = {'path': str(file), 'sha256': digest(file),
                       'home': str(file.parent.parent),
                       'version': command([file, '-version'], env)}
        if tools[name]['version']['status']:
            raise RuntimeError(f'Cannot inspect {name}')
    if tools['java']['home'] != tools['javac']['home']:
        raise RuntimeError('java and javac resolve to different JDK installations')
    home = Path(tools['java']['home'])
    return {'release_target': '21', 'tools': tools,
            'release_sha256': digest(home / 'release'),
            'modules_sha256': digest(home / 'lib/modules')}


def build_measurement_matches(measurement, before, observed_build):
    if not measurement or not re.fullmatch('[0-9a-f]{32,64}', observed_build or ''):
        return False
    # The command ID identifies a build actually observed by the operator.
    # Its retained measurement binds executable hashes to unchanged production
    # source. Current per-unit dependencies/configuration are checked separately.
    changed = check_results([], [], measurement, before)
    return not any(not item['path'].startswith('tests/') for item in changed)


def execution_identity(snapshot):
    identity = dict(snapshot)
    identity['manifests'] = {
        name: {key: value for key, value in record.items() if key != 'archive_sha256'}
        for name, record in snapshot['manifests'].items()}
    return identity


def check_results(results, ids, measurement, before):
    if [row['id'] for row in results] != ids or len(set(ids)) != len(ids):
        raise RuntimeError('Java result inventory differs from the selected cases')
    for row in results:
        if row['status'] not in {'pass', 'fail'}:
            raise RuntimeError(f'Unknown Java case status: {row["id"]}')
        backends = row['backends']
        if row['status'] == 'pass' and (set(backends) != {'compile', 'zx', 'portable', 'native'}
                                      or set(backends.values()) != {'pass'}):
            raise RuntimeError(f'Unsupported passing claim: {row["id"]}')
    for name in ('compiler', 'runner'):
        if measurement['artifacts'][name] != before['artifacts'][name]:
            raise RuntimeError(f'Frozen {name} differs from the inspected artifact')
    for field in ('validated_before_and_after_freeze', 'artifacts_stable', 'imports_stable'):
        if measurement.get(field) is not True:
            raise RuntimeError(f'Missing frozen measurement guarantee: {field}')
    if measurement['capture'].get('suite') != 'java' or not measurement['capture'].get('inputs'):
        raise RuntimeError('Missing Java source capture inventory')
    capture_bytes = json.dumps(measurement['capture'], ensure_ascii=False,
                               separators=(',', ':')).encode()
    if hashlib.sha256(capture_bytes).hexdigest() != measurement['capture_sha256']:
        raise RuntimeError('Frozen source capture digest mismatch')
    verified_sdk_imports({'measurement': measurement}, measurement['capture'])
    expected = {'compiler', 'runner', 'worker', 'reference', 'native_runtime', 'native_headers', 'image_reader'}
    if (set(measurement['artifacts']) != expected
            or not all(re.fullmatch('[0-9a-f]{64}', value)
                       for value in measurement['artifacts'].values())):
        raise RuntimeError('Invalid Java execution artifact inventory')
    changed = []
    for item in measurement['capture']['inputs']:
        file = ROOT / item['path']
        actual = digest(file) if file.is_file() else None
        if actual != item['sha256']:
            changed.append({'path': item['path'], 'recorded': item['sha256'], 'actual': actual})
    return changed


def main():
    global ATTEMPT_DIRECTORY
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path, help='New absolute durable directory outside checkout')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--case', help='Explicit one-case tooling verification; never full coverage')
    mode.add_argument('--full', action='store_true', help='Run the complete reviewed fixture inventory')
    parser.add_argument('--build-measurement', type=Path,
                        help='Retained frozen measurement following an observed build')
    parser.add_argument('--observed-build', help='Command ID of that actually observed build')
    args = parser.parse_args()
    os.chdir(ROOT)
    directory = args.directory.resolve()
    if not args.directory.is_absolute() or directory.is_relative_to(ROOT):
        parser.error('Use an absolute directory outside the checkout')
    directory.mkdir(parents=True, exist_ok=False)
    ATTEMPT_DIRECTORY = directory
    save(directory / 'started.json', {'arguments': sys.argv[1:], 'sdk_rebuilt': False,
                                     'published': False, 'makeflags': QUERY})
    env = dict(os.environ, MAKEFLAGS=QUERY, ZIRAN_ROOT=str(ROOT),
               HARMONY_DESKTOP_RECOVERY='0', TMPDIR=str(directory), BUILD_DIR='build')
    for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                 'GNUMAKEFLAGS', 'MAKEFILES'):
        env.pop(name, None)
    inventory = command(['node', '--input-type=module', '-e',
                         "import {cases} from './tests/coverage/java/cases.ts'; console.log(JSON.stringify(cases.map(x=>x.id)));"], env)
    if inventory['status']:
        raise RuntimeError('Cannot enumerate the Java fixture inventory')
    ids = json.loads(inventory['stdout'])
    verify_inventory(ids)
    save(directory / 'case-inventory.json', ids)
    before = snapshot(env)
    baseline = jdk(env)
    save(directory / 'before.json', before)
    save(directory / 'jdk-before.json', baseline)
    if args.build_measurement:
        with args.build_measurement.open('rb') as source, (directory / 'build-measurement.json').open('xb') as target:
            shutil.copyfileobj(source, target)
        retained = json.loads((directory / 'build-measurement.json').read_text())
    else:
        retained = {}
    linked = build_measurement_matches(retained, before, args.observed_build)
    eligible = (not before['mismatches'] and before['query']['status'] == 0
                and before['recipe']['status'] == 0 and linked)
    save(directory / 'readiness.json', {
        'expected_cases': len(ids), 'eligible_for_full_measurement': eligible,
        'binary_source_link': 'observed build and matching retained measurement' if linked
                             else 'unproven: no observed build with matching retained measurement',
        'observed_build': args.observed_build,
        'build_measurement': str(args.build_measurement) if args.build_measurement else None,
        'build_measurement_sha256': digest(args.build_measurement) if args.build_measurement else None,
        'source_mismatches': before['mismatches'], 'make_query_status': before['query']['status'],
        'next_action': 'C-to-Java lane handoff, then --full with the same observed-build evidence'
                       if eligible else 'Recover the observed build and retained measurement; do not rebuild here.'})
    if not args.full and not args.case:
        print(f'Java preparation saved: {directory}; full eligible={eligible}')
        return
    if args.full and not eligible:
        raise RuntimeError('Full Java run rejected: inspect readiness.json for exact identity evidence')
    # A single explicitly requested case verifies the tooling, even when full
    # current-source provenance is unavailable. It receives no full-suite credit.
    script = '''
import fs from 'node:fs';
import { cases } from './tests/coverage/java/cases.ts';
import { java } from './tests/coverage/java/run.ts';
const [directory, selected] = process.argv.slice(1);
if (JSON.stringify(cases.map(x => x.id)) !== JSON.stringify(JSON.parse(fs.readFileSync(directory + '/case-inventory.json', 'utf8')))) throw Error('Java inventory changed after preparation');
if (selected) { const found = cases.filter(x => x.id === selected); if (found.length !== 1) throw Error('Unknown regression case'); cases.splice(0, cases.length, ...found); }
fs.writeFileSync(directory + '/selected.json', JSON.stringify(cases.map(x => x.id)));
const results = await java(process.cwd(), directory, process.env);
fs.writeFileSync(directory + '/results.json', JSON.stringify(results, null, 2));
fs.writeFileSync(directory + '/measurement.json', JSON.stringify(Reflect.get(results, 'measurement'), null, 2));
'''
    invocation = (['npm', 'run', 'coverage:java', '--', '--output', str(directory / 'java.json')]
                  if args.full else ['node', '--input-type=module', '-e', script,
                                     str(directory), args.case])
    save(directory / 'invocation.json', invocation)
    with (directory / 'run.log').open('x') as log:
        run = subprocess.run(invocation, cwd=ROOT, env=env,
                             stdout=log, stderr=subprocess.STDOUT, timeout=7200)
    save(directory / 'exit.json', {'status': run.returncode})
    after, jdk_after = snapshot(env), jdk(env)
    save(directory / 'after.json', after)
    save(directory / 'jdk-after.json', jdk_after)
    if run.returncode:
        raise RuntimeError(f'Java runner failed: {directory / "run.log"}')
    if args.full:
        report = json.loads((directory / 'java.json').read_text())
        suite, = report['suites']
        if suite['name'] != 'java':
            raise RuntimeError('Expected only the Java suite')
        results, measurement = suite['results'], suite['measurement']
        save(directory / 'results.json', results)
        save(directory / 'measurement.json', measurement)
        # Reuse the production publication validator in read-only mode.
        sys.path.insert(0, str(ROOT / 'scripts'))
        import site_coverage
        import coverage_validation
        current = site_coverage.capture('java')
        save(directory / 'source-after.json', current)
        frozen = coverage_validation.validated_capture(suite)
        if frozen != before['source_capture']:
            raise RuntimeError('Full Java source capture differs from the preparation snapshot')
        coverage_validation.validate(report, suite, frozen, current)
    else:
        results = json.loads((directory / 'results.json').read_text())
        ids = json.loads((directory / 'selected.json').read_text())
        measurement = json.loads((directory / 'measurement.json').read_text())
    changed = check_results(results, ids, measurement, before)
    stable = (execution_identity(before) == execution_identity(after)
              and baseline == jdk_after and not changed)
    passed = sum(row['status'] == 'pass' for row in results)
    save(directory / 'verification.json', {
        'kind': 'java-full-measurement' if args.full else 'java-single-case-tooling-check',
        'cases': len(ids), 'passed': passed, 'failed': len(ids) - passed,
        'source_and_artifacts_stable': stable, 'changed_capture_inputs': changed,
        'cache_archive_observations': {
            stage: {name: record['archive_sha256'] for name, record in snapshot['manifests'].items()}
            for stage, snapshot in [('before', before), ('after', after)]},
        'eligible_for_current_coverage': bool(args.full and eligible and stable),
        'jdk_release_21_compilation': 'completed by the reference runner'})
    if not stable:
        raise RuntimeError('Java reproducibility check rejected source, artifact or JDK drift')
    if args.case and passed != 1:
        raise RuntimeError('The selected Java regression failed; its result remains in results.json')
    print(f'Java {len(ids)} cases: {passed} pass; stable artifacts/source/JDK; {directory}')


if __name__ == '__main__':
    try:
        main()
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        if ATTEMPT_DIRECTORY is not None:
            save(ATTEMPT_DIRECTORY / 'failure.json', {'error': str(error),
                                                     'type': type(error).__name__})
        print(str(error), file=sys.stderr)
        sys.exit(1)
