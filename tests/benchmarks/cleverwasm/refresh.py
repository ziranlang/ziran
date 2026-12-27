"""Refresh the fixed 65 and separate 11, optionally all 162 original inputs.

Run from the canonical checkout through desktop_run under the shared bench lock.
Retained upstream inputs are verified and copied; prior ZX artifacts are unused.
"""
import argparse
import copy
import csv
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import resource
import shutil
import statistics
import subprocess
import sys
from time import monotonic
from budget import execute, failure, MemoryBudget

ROOT = Path(__file__).resolve().parents[3]
HARNESS = ROOT / 'tests/benchmarks/cleverwasm'
ADDITIONAL = [17, 18, 19, 20, 21, 22, 25, 34, 37, 38, 45]
ARCHIVES = {
    'upstream': 'ba01798a15b17bf09b4e73c371527fd2107a47460010d1be69514113dbf34bec',
    'suite': '7a8ca909c6495149ce48a64f57689f2db5b92def34bef820136410a0fcf87243',
    'compiler': '6d893d63ff084882714215c791c977895a7525a8bdf8a16814d6be67a6e72fdf',
}


def now():
    return datetime.now(timezone.utc).isoformat(timespec='seconds')


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def read(path):
    return json.loads(path.read_text())


def save(path, data):
    temporary = path.with_suffix(path.suffix + '.tmp')
    temporary.write_text(json.dumps(data, indent=2) + '\n')
    temporary.replace(path)


def manifest(folder):
    return {str(p.relative_to(folder)): digest(p)
            for p in sorted(folder.rglob('*')) if p.is_file()}


def verify_manifest(folder, expected):
    if manifest(folder) != expected:
        raise ValueError('Frozen capture inputs changed: ' + str(folder))


def verify_toolchains(revision):
    """The recorded toolchains must still be the same bytes at their recorded
    paths. A key that names a real executable must also still resolve on PATH
    to that exact path; role aliases such as external-host-compiler name no
    executable and are pinned by their recorded path alone."""
    for tool, value in revision['toolchains'].items():
        found = shutil.which(tool)
        assert found is None or str(Path(found).resolve()) == value['path'], tool
        assert digest(Path(value['path'])) == value['sha256'], tool


def git(*args):
    return execute(['git', *args], cwd=ROOT, phase='revision metadata').stdout.decode().strip()


def copy_file(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)
    if digest(source) != digest(destination):
        raise ValueError('Copy changed: ' + str(source))


def snapshot():
    paths = [ROOT / name for name in ('Makefile', 'tools/compiler-cache.py',
             'src/compiler/tools/sources.list', 'zx-runtime/portable.mk', 'zx-runner/desktop.mk')]
    for sub in ['src', 'modules/host', 'modules/bytes', 'modules/crypto', 'modules/javascript',
                'modules/json', 'modules/math', 'modules/pcre2', 'modules/text', 'modules/time',
                'tests/benchmarks/cleverwasm']:
        paths.extend(p for p in (ROOT / sub).rglob('*') if p.is_file() and
                     p.suffix in {'.h', '.inc', '.def', '.c', '.py', '.sh', '.cpp', '.S', '.m', '.mk', '.generic'})
    return {str(p.relative_to(ROOT)): digest(p) for p in sorted(paths)}


def selection(baseline, all_inputs=False):
    rows = baseline['workloads']
    fixed = [i for i, row in enumerate(rows) if 'error' not in row['build']]
    assert len(rows) == 162 and len(fixed) == 65
    assert set(fixed).isdisjoint(ADDITIONAL) and len(set(ADDITIONAL)) == 11
    expanded = fixed + ADDITIONAL
    remaining = [i for i in range(len(rows)) if i not in expanded]
    return fixed, expanded, expanded + remaining if all_inputs else expanded


# The historical reports precede the DataView, quiet NaN and host-call fixes.
# Bind the exception to both reports and the complete generator, including WABT.
TRANSITION = {
    'previous-fixed.json': 'b70c448830c04cf0a94beddbc8f16a60f09ea382899e56696cbe42dd3c130cf5',
    'previous-expanded.json': '9ecb73455f7c08e0c2927c8e38f06f4cfc4acd1a16f133d955e96a8c22501cec',
    'wasm2c': 'c58625569940e8d76d3b4d921865f98b147fbb980933744b81e33fb47b214598',
    'adapt.py': 'ba72a7371c085f64f8d8f0359479be900bc1341972793e479f327de9153e02c0',
    'bits.h': '799bb55fd939a22d4250bd2ddd7a646b125c3c465114c7e53b5c8a23141ebfa1',
    'guest.h': '5d1b180a9ea45cce41abc512d9fe1acdea385adfe6486bbff3708fc00530b449',
    'indirect.py': '4acbdc624bca8e828b237b30ab16350461c785c65a1ff7cd5ed0f27473ed2107',
}


def adapter_transition(work, revision):
    for name, expected in TRANSITION.items():
        if name.endswith('.json'):
            actual = digest(work / name)
        elif name == 'wasm2c':
            actual = revision['wasm2c']
        else:
            actual = revision['harness'][name]
        if actual != expected:
            raise ValueError('Unreviewed guest adapter transition: ' + name)
    return '17 December to ZX01: direct DataView receiver binding, quiet NaNs and updated host calls'


def record_source(folder, build, previous, *, adapter_change=None):
    # Newly attempted inputs need not have a previously generated adapter.
    # Whenever a known adapter exists, keep its source identity comparable.
    # A sanctioned change records its provenance instead of failing.
    source = folder / 'bench.c'
    if source.exists():
        build['source_sha256'] = digest(source)
        known = sorted({row['build']['source_sha256'] for row in previous
                        if row['build'].get('source_sha256')
                        and row['build']['source_sha256'] != build['source_sha256']})
        if known:
            if not adapter_change:
                raise ValueError('Guest adapter changed')
            build['adapter_change'] = {'from': known, 'to': build['source_sha256'],
                                       'reason': adapter_change}


def main(options):
    if options.work.exists():
        raise ValueError('Fresh output directory required; inspect saved receipt before retrying')
    with MemoryBudget(options.memory_mib, options.cpu) as budget:
        try:
            if options.reuse_frozen:
                remainder(options, budget)
            elif options.remeasure_errors:
                remeasure(options, budget)
            else:
                refresh(options, budget)
        except Exception as error:
            if budget.record_path:
                save(options.work / 'failed.json', {'finished': now(), 'status': 'failed',
                     'type': str(type(error)), 'error': str(error), **failure(error)})
            raise
        finally:
            if budget.record_path:
                save(options.work / 'resource-budget.json', budget.snapshot())


def refresh(options, budget):
    # Import the captured harness without adding bytecode files to its manifest.
    sys.dont_write_bytecode = True
    work = options.work.resolve()
    retained = options.inputs.resolve()
    if options.external_calls and not options.all:
        raise ValueError('--external-calls requires --all to include both external fixtures')
    if work.exists():
        raise ValueError('Fresh output directory required; inspect saved receipt before retrying')
    available = int(next(line.split()[1] for line in Path('/proc/meminfo').read_text().splitlines()
                         if line.startswith('MemAvailable:'))) * 1024
    if available < (options.memory_mib + 2048) * 1048576:
        raise ValueError('Insufficient measured memory for task allowance plus 2GiB headroom')
    if shutil.disk_usage(work.parent).free < 4 * 1024**3:
        raise ValueError('Need 4GiB scratch admission')
    work.mkdir()
    budget.record_path = work / 'command-resources.jsonl'
    save(work / 'submitted.json', {'started': now(), 'command': sys.argv,
         'memory_allowance_mib': options.memory_mib, 'headroom_mib': 2048,
         'memory_enforcement': budget.snapshot(),
         'available_memory_bytes': available, 'status': 'running',
         'capture_scope': 'full162' if options.all else 'expanded76'})
    baseline_path = ROOT / 'tests/benchmarks/suites/cleverwasm.json'
    baseline = read(baseline_path)
    copy_file(ROOT / 'site/assets/cleverwasm-benchmarks-linux.json', work / 'previous-fixed.json')
    copy_file(ROOT / 'tests/benchmarks/suites/cleverwasm-expanded.json', work / 'previous-expanded.json')
    previous = read(work / 'previous-fixed.json')
    previous_expanded = read(work / 'previous-expanded.json')
    cases = read(retained / 'cases.json')
    fixed, expanded_indices, selected = selection(baseline, options.all)
    assert len(cases) == len(baseline['workloads']) == 162
    assert len({case['id'] for case in cases}) == 162
    assert baseline['affinity'] == options.cpu and options.cpu in os.sched_getaffinity(0)
    for case, row in zip(cases, baseline['workloads'], strict=True):
        assert all(case[k] == row[k] for k in ['id', 'args', 'sha256', 'export'])
        assert (int(case['expected'][0]) & 0xffffffff) == row['expected']
        assert digest(retained / case['wasm']) == case['sha256']
    for name, expected in ARCHIVES.items():
        assert digest(retained / (name + '.tar.gz')) == expected
    assert digest(retained / 'clever-jit') == baseline['host_sha256']
    assert read(retained / 'tooling/node_modules/wabt/package.json')['version'] == '1.0.39'
    before = snapshot()
    save(work / 'inputs-before.json', before)
    os.environ.update(MAKEFLAGS='-j1', ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(ROOT / 'build'))
    execute(['make', '-s', '-j1', 'BUILD_DIR=build', 'build/ziran-compile', 'build/ziran-run'],
            cwd=ROOT, phase='canonical compiler and runner build')
    assert snapshot() == before, 'Inputs changed during canonical build'
    for name in ['ziran-compile', 'ziran-run']:
        copy_file(ROOT / 'build' / name, work / name)
    for name in ['cases.json', 'clever-jit']:
        copy_file(retained / name, work / name)
    for case in cases:
        copy_file(retained / case['wasm'], work / case['wasm'])
    frozen = work / 'harness'
    frozen.mkdir()
    for source in HARNESS.iterdir():
        if source.suffix in {'.py', '.h', '.c', '.sh'}:
            copy_file(source, frozen / source.name)
    sdk = work / 'sdk'
    # Even a C entry can import SDK code for value parents and JSON. Keep
    # those implementation files and their shared headers in the frozen SDK.
    for sub in ['src', 'modules/host', 'modules/javascript', 'modules/json',
                'modules/bytes', 'modules/math', 'modules/text', 'modules/time']:
        for source in (ROOT / sub).rglob('*'):
            if source.is_file() and (source.suffix in {'.h', '.inc', '.def'} or
                                     (sub == 'modules/javascript' and source.suffix == '.c') or
                                     source.name in {'compiled.c', 'provider_abi.c'}):
                copy_file(source, sdk / source.relative_to(ROOT))
    sdk_inputs = manifest(sdk)
    save(work / 'sdk.json', sdk_inputs)
    frozen_baseline = work / 'baseline.json'
    copy_file(baseline_path, frozen_baseline)
    assert read(frozen_baseline) == baseline, 'Baseline changed during capture'
    # Canonical sources need to be stable only through this build/freeze window.
    # All later translation, packaging and comparison use the captured inputs.
    assert snapshot() == before, 'Inputs changed while freezing the capture'
    assert all(before[name] == value for name, value in sdk_inputs.items())
    harness_inputs = manifest(frozen)
    assert all(before[str((HARNESS / name).relative_to(ROOT))] == value
               for name, value in harness_inputs.items())
    toolchains = {}
    for tool in ['clang-19', 'clang', 'opt-19', 'llc-19', 'ld', 'cc', 'python3']:
        file = Path(shutil.which(tool)).resolve()
        toolchains[tool] = {'path': str(file), 'sha256': digest(file)}
    sys.path.insert(0, str(frozen))
    from build import build_external_host, EXTERNAL_CASES
    external_host = build_external_host(work, options.cpu, root=ROOT) if options.external_calls else None
    if external_host:
        toolchains['external-host-compiler'] = {'path': external_host['compiler'],
                                               'sha256': external_host['compiler_sha256']}
    assert snapshot() == before, 'Inputs changed during external host build'
    wasm2c = retained / 'tooling/node_modules/.bin/wasm2c'
    revision = dict(base=git('rev-parse', 'HEAD'), modified=bool(git('status', '--porcelain', '--', 'src', 'Makefile')),
        source_status='Canonical build and freeze verified stable; consumed frozen inputs verified after capture.',
        source_changes={p: before.get(p) for p in git('diff', '--name-only', 'HEAD', '--', 'src', 'Makefile', 'tests/benchmarks/cleverwasm').splitlines()},
        source_snapshot_sha256=digest(work / 'inputs-before.json'), source_files=len(before),
        compiler=digest(work / 'ziran-compile'), runner=digest(work / 'ziran-run'), format='ZX01',
        sdk_sha256=digest(work / 'sdk.json'), manifest_sha256=digest(work / 'cases.json'),
        host_revision=git('-C', 'modules/host', 'rev-parse', 'HEAD'),
        harness=harness_inputs, baseline_sha256=digest(frozen_baseline),
        captured=now(), wabt='1.0.39', wasm2c=digest(wasm2c), toolchains=toolchains,
        refresh_driver_sha256=harness_inputs['refresh.py'])
    if external_host:
        revision['external_host'] = external_host
        revision['external_host_receipt_sha256'] = digest(work / 'external-host.json')
    if options.adapter_transition:
        revision['adapter_transition'] = adapter_transition(work, revision)
    save(work / 'revision.json', revision)
    print(now(), 'frozen', revision['base'], revision['compiler'], revision['runner'], flush=True)
    from build import package
    from run import check, measure, PAIRS, WARMUPS, SAMPLES, TIMEOUT, CLEVER, CORPUS
    from compare import medians
    assert [PAIRS, WARMUPS, SAMPLES, TIMEOUT, CLEVER, CORPUS] == [baseline[k] for k in
        ['pairs', 'warmups', 'samples', 'timeout', 'clever', 'corpus']]
    os.environ.update(ZIRAN_ROOT=str(sdk), BUILD_DIR=str(work), MAKEFLAGS='-j1',
        PATH=str(wasm2c.parent) + ':' + os.environ['PATH'])
    env = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_')}
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    os.sched_setaffinity(0, {options.cpu})
    (work / 'zx').mkdir()
    measured = {}
    for index in selected:
        case = cases[index]
        folder = work / 'zx' / str(index)
        start = monotonic()
        print(now(), 'building', index, case['id'], flush=True)
        build = package(work, case, folder,
                        external=options.external_calls and case['id'] in EXTERNAL_CASES)
        build['packaging_seconds'] = monotonic() - start
        record_source(folder, build, [report['workloads'][index]
                                      for report in (previous, previous_expanded)],
                      adapter_change=revision.get('adapter_transition'))
        if (folder / 'diagnostic').exists():
            build['diagnostic_sha256'] = digest(folder / 'diagnostic')
        if 'error' not in build:
            assert digest(folder / 'app/ziran-run') == revision['runner']
        save(folder / 'build.json', build)
        validated = check(work, case, index, env)
        if (folder / 'entries.tsv').exists():
            validated['profile_sha256'] = digest(folder / 'entries.tsv')
        save(folder / 'validation.json', validated)
        row = measure(work, case, index, env, validated)
        row['measured'] = now()
        measured[index] = row
        save(folder / 'measured.json', row)
        print(now(), 'measured', index, case['id'], medians(row, zx01=True, phases=True),
              row['build'].get('error', ''), flush=True)
        if len(measured) == 65:
            assemble(work / 'fixed.json', baseline, frozen_baseline, measured, revision, 'fixed65')
        if len(measured) == len(expanded_indices):
            assemble(work / 'expanded.json', baseline, frozen_baseline, measured, revision, 'expanded76')
            expanded = read(work / 'expanded.json')
            expanded['extension'] = {'fixed_sha256': digest(work / 'fixed.json'), 'added_indices': ADDITIONAL}
            save(work / 'expanded.json', expanded)
    reports = ['fixed', 'expanded']
    if options.all:
        assemble(work / 'full.json', baseline, frozen_baseline, measured, revision, 'full162')
        full = read(work / 'full.json')
        full['extension'] = {'fixed_sha256': digest(work / 'fixed.json'),
                             'expanded_sha256': digest(work / 'expanded.json'),
                             'added_indices': selected[len(expanded_indices):]}
        save(work / 'full.json', full)
        reports.append('full')
    after = snapshot()
    save(work / 'inputs-after.json', after)
    changed = {name: {'before': before.get(name), 'after': after.get(name)}
               for name in sorted(before.keys() | after.keys())
               if before.get(name) != after.get(name)}
    save(work / 'canonical-changes.json', changed)
    for name in reports:
        result = execute([sys.executable, '-B', frozen / 'compare.py', '--zx01', '--baseline',
                          frozen_baseline, work / (name + '.json')],
                         cwd=work, phase='compare ' + name).stdout
        (work / (name + '-comparison.json')).write_bytes(result)
    verify_manifest(sdk, sdk_inputs)
    verify_manifest(frozen, revision['harness'])
    assert digest(work / 'sdk.json') == revision['sdk_sha256']
    assert digest(frozen_baseline) == revision['baseline_sha256']
    assert digest(work / 'ziran-compile') == revision['compiler']
    assert digest(work / 'ziran-run') == revision['runner']
    if external_host:
        assert digest(work / 'zx-host') == external_host['driver_sha256']
        assert digest(work / 'external-host.json') == revision['external_host_receipt_sha256']
        verify_manifest(work / 'external-host-inputs', external_host['captured_inputs'])
    assert digest(work / 'clever-jit') == baseline['host_sha256']
    assert digest(work / 'cases.json') == revision['manifest_sha256']
    assert all(digest(work / case['wasm']) == case['sha256'] for case in cases)
    assert digest(wasm2c) == revision['wasm2c']
    assert all(digest(Path(value['path'])) == value['sha256'] for value in toolchains.values())
    receipt = read(work / 'submitted.json')
    receipt.update(status='verified', finished=now(), compiler=revision['compiler'], runner=revision['runner'],
        source_snapshot_sha256=revision['source_snapshot_sha256'],
        canonical_sources_unchanged=not changed,
        canonical_changes_sha256=digest(work / 'canonical-changes.json'),
        consumed_inputs_unchanged=True, fixed_sha256=digest(work / 'fixed.json'),
        expanded_sha256=digest(work / 'expanded.json'),
        memory_enforcement=budget.snapshot(),
        command_resources_sha256=digest(work / 'command-resources.jsonl'),
        peak_child_rss_kib=resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)
    if options.all:
        receipt['full_sha256'] = digest(work / 'full.json')
    save(work / 'receipt.json', receipt)
    print(now(), 'verified', receipt, flush=True)


def remainder(options, budget):
    # Complete an unfinished full162 capture with exactly its frozen inputs.
    sys.dont_write_bytecode = True
    source = options.reuse_frozen.resolve()
    work = options.work.resolve()
    retained = options.inputs.resolve()
    if work.exists():
        raise ValueError('Fresh output directory required; inspect saved receipt before retrying')
    if read(source / 'submitted.json')['capture_scope'] != 'full162' or (source / 'receipt.json').exists():
        raise ValueError('Source must be an unfinished full162 capture')
    revision = read(source / 'revision.json')
    baseline = read(source / 'baseline.json')
    cases = read(source / 'cases.json')
    order = selection(baseline, True)[2]
    finished = [i for i in order if (source / 'zx' / str(i) / 'measured.json').exists()]
    missing = [i for i in order if i not in finished]
    if sorted(options.indices) != sorted(missing):
        raise ValueError('Indices must be exactly the unmeasured rows: ' + ','.join(map(str, sorted(missing))))
    earlier = {i: digest(source / 'zx' / str(i) / 'measured.json') for i in finished}
    available = int(next(line.split()[1] for line in Path('/proc/meminfo').read_text().splitlines()
                         if line.startswith('MemAvailable:'))) * 1024
    if available < (options.memory_mib + 2048) * 1048576:
        raise ValueError('Insufficient measured memory for task allowance plus 2GiB headroom')
    if shutil.disk_usage(work.parent).free < 4 * 1024**3:
        raise ValueError('Need 4GiB scratch admission')
    work.mkdir()
    budget.record_path = work / 'command-resources.jsonl'
    save(work / 'submitted.json', {'started': now(), 'command': sys.argv,
         'memory_allowance_mib': options.memory_mib, 'headroom_mib': 2048,
         'available_memory_bytes': available, 'status': 'running',
         'capture_scope': 'full162-remainder', 'source': str(source),
         'source_revision_sha256': digest(source / 'revision.json'), 'indices': missing,
         'driver_sha256': digest(Path(__file__))})
    names = ['ziran-compile', 'ziran-run', 'cases.json', 'clever-jit', 'baseline.json', 'revision.json',
             'sdk.json', 'previous-fixed.json', 'previous-expanded.json', 'fixed.json', 'expanded.json']
    if 'external_host' in revision:
        names.extend(['zx-host', 'external-host.json'])
        copy_captured_folder(source, work, 'external-host-inputs')
    for name in names:
        copy_file(source / name, work / name)
    for case in cases:
        copy_file(source / case['wasm'], work / case['wasm'])
    for folder in ['harness', 'sdk']:
        for path in sorted((source / folder).rglob('*')):
            if path.is_file():
                copy_file(path, work / path.relative_to(source))
    wasm2c = retained / 'tooling/node_modules/.bin/wasm2c'

    def verify():
        verify_manifest(work / 'sdk', read(work / 'sdk.json'))
        verify_manifest(work / 'harness', revision['harness'])
        assert digest(work / 'sdk.json') == revision['sdk_sha256']
        assert digest(work / 'baseline.json') == revision['baseline_sha256']
        assert digest(work / 'ziran-compile') == revision['compiler']
        assert digest(work / 'ziran-run') == revision['runner']
        assert digest(work / 'clever-jit') == baseline['host_sha256']
        assert digest(work / 'cases.json') == revision['manifest_sha256']
        assert all(digest(work / case['wasm']) == case['sha256'] for case in cases)
        assert digest(wasm2c) == revision['wasm2c']
        if 'adapter_transition' in revision:
            if adapter_transition(work, revision) != revision['adapter_transition']:
                raise ValueError('Changed adapter transition')
        if 'external_host' in revision:
            assert digest(work / 'zx-host') == revision['external_host']['driver_sha256']
            assert digest(work / 'external-host.json') == revision['external_host_receipt_sha256']
            verify_manifest(work / 'external-host-inputs', revision['external_host']['captured_inputs'])
        verify_toolchains(revision)
        assert all(digest(source / 'zx' / str(i) / 'measured.json') == value for i, value in earlier.items())

    verify()
    assert baseline['affinity'] == options.cpu and options.cpu in os.sched_getaffinity(0)
    sys.path.insert(0, str(work / 'harness'))
    from build import package
    if 'external_host' in revision:
        from build import EXTERNAL_CASES
    from run import check, measure, PAIRS, WARMUPS, SAMPLES, TIMEOUT, CLEVER, CORPUS
    from compare import medians
    assert [PAIRS, WARMUPS, SAMPLES, TIMEOUT, CLEVER, CORPUS] == [baseline[k] for k in
        ['pairs', 'warmups', 'samples', 'timeout', 'clever', 'corpus']]
    os.environ.update(ZIRAN_ROOT=str(work / 'sdk'), BUILD_DIR=str(work), MAKEFLAGS='-j1',
        PATH=str(wasm2c.parent) + ':' + os.environ['PATH'])
    env = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_')}
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    os.sched_setaffinity(0, {options.cpu})
    previous = [read(work / 'previous-fixed.json'), read(work / 'previous-expanded.json')]
    (work / 'zx').mkdir()
    print(now(), 'frozen', source, revision['compiler'], revision['runner'], flush=True)
    measured = {}
    for index in missing:
        case = cases[index]
        folder = work / 'zx' / str(index)
        start = monotonic()
        print(now(), 'building', index, case['id'], flush=True)
        if 'external_host' in revision and case['id'] in EXTERNAL_CASES:
            build = package(work, case, folder, external=True)
        else:
            build = package(work, case, folder)
        build['packaging_seconds'] = monotonic() - start
        record_source(folder, build, [report['workloads'][index] for report in previous],
                      adapter_change=revision.get('adapter_transition'))
        if (folder / 'diagnostic').exists():
            build['diagnostic_sha256'] = digest(folder / 'diagnostic')
        if 'error' not in build:
            assert digest(folder / 'app/ziran-run') == revision['runner']
        save(folder / 'build.json', build)
        validated = check(work, case, index, env)
        if (folder / 'entries.tsv').exists():
            validated['profile_sha256'] = digest(folder / 'entries.tsv')
        save(folder / 'validation.json', validated)
        row = measure(work, case, index, env, validated)
        row['measured'] = now()
        measured[index] = row
        save(folder / 'measured.json', row)
        print(now(), 'measured', index, case['id'], medians(row, zx01=True, phases=True),
              row['build'].get('error', ''), flush=True)
    combined = {i: read(source / 'zx' / str(i) / 'measured.json') for i in finished}
    combined.update(measured)
    composed = dict(revision, composition=dict(
        interrupted=dict(work=str(source), submitted_sha256=digest(source / 'submitted.json'),
                         indices=finished, measured_sha256={str(i): v for i, v in earlier.items()}),
        remainder=dict(work=str(work), indices=missing, driver_sha256=digest(Path(__file__)))))
    assemble(work / 'full.json', baseline, work / 'baseline.json',
             {i: combined[i] for i in order}, composed, 'full162')
    full = read(work / 'full.json')
    full['extension'] = {'fixed_sha256': digest(work / 'fixed.json'),
                         'expanded_sha256': digest(work / 'expanded.json'),
                         'added_indices': order[76:], 'remeasured_indices': missing}
    save(work / 'full.json', full)
    for name in ['fixed', 'expanded', 'full']:
        result = subprocess.check_output([sys.executable, '-B', work / 'harness/compare.py', '--zx01', '--baseline',
                                          work / 'baseline.json', work / (name + '.json')], cwd=work)
        (work / (name + '-comparison.json')).write_bytes(result)
    verify()
    receipt = read(work / 'submitted.json')
    receipt.update(status='verified', finished=now(), compiler=revision['compiler'], runner=revision['runner'],
        consumed_inputs_unchanged=True, full_sha256=digest(work / 'full.json'),
        memory_enforcement=budget.snapshot(),
        command_resources_sha256=digest(work / 'command-resources.jsonl'),
        peak_child_rss_kib=resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)
    save(work / 'receipt.json', receipt)
    print(now(), 'verified', receipt, flush=True)


def copy_captured_folder(source, work, folder):
    """Copy one captured input tree under work, keeping each path relative to
    the tree's own root so the manifest recorded at capture time still
    matches after the copy."""
    for path in sorted((source / folder).rglob('*')):
        if path.is_file():
            copy_file(path, work / folder / path.relative_to(source / folder))


def remeasure_targets(indices, errored):
    """Validate a --indices selection for a remeasure: a nonempty,
    duplicate-free subset of the source capture's errored rows. Rows outside
    the selection keep their original results, so unchanged failures (such as
    load timeouts with no fix) are neither repeated nor dropped."""
    targets = sorted(indices)
    if not targets:
        raise ValueError('Empty index selection: name the errored rows to remeasure')
    if len(set(targets)) != len(targets):
        raise ValueError('Duplicate indices in selection')
    outside = [str(i) for i in targets if i not in errored]
    if outside:
        raise ValueError('Indices not among the errored rows ('
                         + ','.join(map(str, sorted(errored))) + '): ' + ','.join(outside))
    return targets


def proven_inlined(indices, measured):
    """Remeasured targets whose profile proves the inlined guest path. An
    unproven (None) or refuted verdict is never counted as verified."""
    return [i for i in indices
            if measured[i]['build'].get('guest_implementation_inlined') is True]


def verified_rows(source, order):
    receipt = read(source / 'receipt.json')
    for name in ('full', 'fixed', 'expanded'):
        if digest(source / (name + '.json')) != receipt[name + '_sha256']:
            raise ValueError('Changed source report: ' + name)
    full = read(source / 'full.json')
    if full['attempted_indices'] != order or full['ziran'] != read(source / 'revision.json'):
        raise ValueError('Changed source order or revision')
    for index in order:
        if read(source / 'zx' / str(index) / 'measured.json') != full['workloads'][index]:
            raise ValueError('Changed source measurement: ' + str(index))
    return full['workloads']


def remeasure(options, budget):
    # Measure a selected subset of the errored rows of a completed full162
    # capture: its frozen inputs and driver with the current canonical
    # harness, which carries the profile validation and adapter fixes those
    # rows predate. Unselected rows keep their original measured results.
    sys.dont_write_bytecode = True
    source = options.remeasure_errors.resolve()
    work = options.work.resolve()
    retained = options.inputs.resolve()
    if work.exists():
        raise ValueError('Fresh output directory required; inspect saved receipt before retrying')
    if read(source / 'submitted.json').get('capture_scope') != 'full162' or \
            read(source / 'receipt.json').get('status') != 'verified':
        raise ValueError('Source must be a completed, verified full162 capture')
    if not options.external_calls:
        raise ValueError('External fixtures require the real public-call host')
    if 'external_host' not in read(source / 'revision.json'):
        raise ValueError('Source capture built no external host')
    revision = read(source / 'revision.json')
    baseline = read(source / 'baseline.json')
    cases = read(source / 'cases.json')
    order = selection(baseline, True)[2]
    rows = verified_rows(source, order)
    errored = [i for i in order if 'error' in rows[i]['build']]
    targets = remeasure_targets(options.indices, errored)
    earlier = {i: digest(source / 'zx' / str(i) / 'measured.json')
               for i in order if i not in targets}
    original = {i: digest(source / 'zx' / str(i) / 'measured.json') for i in targets}
    available = int(next(line.split()[1] for line in Path('/proc/meminfo').read_text().splitlines()
                         if line.startswith('MemAvailable:'))) * 1024
    if available < (options.memory_mib + 2048) * 1048576:
        raise ValueError('Insufficient measured memory for task allowance plus 2GiB headroom')
    if shutil.disk_usage(work.parent).free < 4 * 1024**3:
        raise ValueError('Need 4GiB scratch admission')
    work.mkdir()
    budget.record_path = work / 'command-resources.jsonl'
    harness = work / 'harness'
    harness.mkdir()
    for item in HARNESS.iterdir():
        if item.suffix in {'.py', '.h', '.c', '.sh'}:
            copy_file(item, harness / item.name)
    save(work / 'submitted.json', {'started': now(), 'command': sys.argv,
         'memory_allowance_mib': options.memory_mib, 'headroom_mib': 2048,
         'available_memory_bytes': available, 'status': 'running',
         'capture_scope': 'full162-remeasure', 'source': str(source),
         'source_receipt_sha256': digest(source / 'receipt.json'), 'indices': targets,
         'source_errored_indices': errored,
         'harness_manifest': manifest(harness), 'driver_sha256': digest(Path(__file__))})
    for name in ['ziran-compile', 'ziran-run', 'cases.json', 'clever-jit', 'baseline.json',
                 'revision.json', 'sdk.json', 'previous-fixed.json', 'previous-expanded.json',
                 'fixed.json', 'expanded.json', 'zx-host', 'external-host.json']:
        copy_file(source / name, work / name)
    for case in cases:
        copy_file(source / case['wasm'], work / case['wasm'])
    for folder in ['sdk', 'external-host-inputs']:
        copy_captured_folder(source, work, folder)
    wasm2c = retained / 'tooling/node_modules/.bin/wasm2c'

    def verify():
        verify_manifest(work / 'sdk', read(work / 'sdk.json'))
        assert manifest(work / 'harness') == read(work / 'submitted.json')['harness_manifest']
        assert digest(work / 'sdk.json') == revision['sdk_sha256']
        assert digest(work / 'baseline.json') == revision['baseline_sha256']
        assert digest(work / 'ziran-compile') == revision['compiler']
        assert digest(work / 'ziran-run') == revision['runner']
        assert digest(work / 'clever-jit') == baseline['host_sha256']
        assert digest(work / 'cases.json') == revision['manifest_sha256']
        assert all(digest(work / case['wasm']) == case['sha256'] for case in cases)
        assert digest(wasm2c) == revision['wasm2c']
        assert digest(work / 'zx-host') == revision['external_host']['driver_sha256']
        assert digest(work / 'external-host.json') == revision['external_host_receipt_sha256']
        verify_manifest(work / 'external-host-inputs', revision['external_host']['captured_inputs'])
        verify_toolchains(revision)
        assert all(digest(source / 'zx' / str(i) / 'measured.json') == value
                   for i, value in earlier.items())

    verify()
    assert baseline['affinity'] == options.cpu and options.cpu in os.sched_getaffinity(0)
    sys.path.insert(0, str(harness))
    from build import package, EXTERNAL_CASES
    from run import check, measure, PAIRS, WARMUPS, SAMPLES, TIMEOUT, CLEVER, CORPUS
    from compare import medians
    assert [PAIRS, WARMUPS, SAMPLES, TIMEOUT, CLEVER, CORPUS] == [baseline[k] for k in
        ['pairs', 'warmups', 'samples', 'timeout', 'clever', 'corpus']]
    os.environ.update(ZIRAN_ROOT=str(work / 'sdk'), BUILD_DIR=str(work), MAKEFLAGS='-j1',
        PATH=str(wasm2c.parent) + ':' + os.environ['PATH'])
    env = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_')}
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    os.sched_setaffinity(0, {options.cpu})
    previous = [read(work / 'previous-fixed.json'), read(work / 'previous-expanded.json')]
    (work / 'zx').mkdir()
    print(now(), 'frozen', source, revision['compiler'], revision['runner'], flush=True)
    measured = {}
    for index in targets:
        case = cases[index]
        folder = work / 'zx' / str(index)
        start = monotonic()
        print(now(), 'building', index, case['id'], flush=True)
        build = package(work, case, folder, external=case['id'] in EXTERNAL_CASES)
        build['packaging_seconds'] = monotonic() - start
        record_source(folder, build, [report['workloads'][index] for report in previous],
                      adapter_change='remeasured with the current canonical harness; '
                      'the original capture predates its guest-adapter fixes')
        if (folder / 'diagnostic').exists():
            build['diagnostic_sha256'] = digest(folder / 'diagnostic')
        if 'error' not in build:
            assert digest(folder / 'app/ziran-run') == revision['runner']
        save(folder / 'build.json', build)
        validated = check(work, case, index, env)
        if (folder / 'entries.tsv').exists():
            validated['profile_sha256'] = digest(folder / 'entries.tsv')
        save(folder / 'validation.json', validated)
        row = measure(work, case, index, env, validated)
        row['measured'] = now()
        measured[index] = row
        save(folder / 'measured.json', row)
        print(now(), 'measured', index, case['id'], medians(row, zx01=True, phases=True),
              row['build'].get('error', ''), flush=True)
    combined = {i: rows[i] for i in earlier}
    combined.update(measured)
    composed = dict(revision, composition=dict(
        completed=dict(work=str(source), receipt_sha256=digest(source / 'receipt.json'),
                       indices=order, measured_sha256={str(i): v for i, v in earlier.items()}),
        remeasure=dict(work=str(work), indices=targets, driver_sha256=digest(Path(__file__)),
                       harness_sha256=digest(work / 'submitted.json'),
                       original_measured_sha256={str(i): v for i, v in original.items()})))
    assemble(work / 'full.json', baseline, work / 'baseline.json',
             {i: combined[i] for i in order}, composed, 'full162')
    full = read(work / 'full.json')
    full['extension'] = {'fixed_sha256': digest(work / 'fixed.json'),
                         'expanded_sha256': digest(work / 'expanded.json'),
                         'added_indices': order[76:], 'remeasured_indices': targets}
    save(work / 'full.json', full)
    for name in ['fixed', 'expanded', 'full']:
        result = subprocess.check_output([sys.executable, '-B', harness / 'compare.py', '--zx01',
                                          '--baseline', work / 'baseline.json', work / (name + '.json')],
                                         cwd=work)
        (work / (name + '-comparison.json')).write_bytes(result)
    verify()
    receipt = read(work / 'submitted.json')
    receipt.update(status='verified', finished=now(), compiler=revision['compiler'],
        runner=revision['runner'], consumed_inputs_unchanged=True,
        memory_enforcement=budget.snapshot(),
        command_resources_sha256=digest(work / 'command-resources.jsonl'),
        full_sha256=digest(work / 'full.json'),
        peak_child_rss_kib=resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss,
        remeasure_outcome=dict(
            fixed=[i for i in targets if 'error' not in measured[i]['build']],
            still_errored=[i for i in targets if 'error' in measured[i]['build']],
            proven_inlined=proven_inlined(targets, measured),
            inline_verdicts={str(i): {'inlined': measured[i]['build'].get('guest_implementation_inlined'),
                                      'proof': measured[i]['build'].get('guest_implementation_proof', '')}
                             for i in targets if 'guest_implementation_inlined' in measured[i]['build']}))
    save(work / 'receipt.json', receipt)
    print(now(), 'verified', receipt, flush=True)


def assemble(path, baseline, baseline_path, measured, revision, scope):
    from compare import medians
    report = {k: copy.deepcopy(v) for k, v in baseline.items() if k not in {'workloads', 'measured', 'ziran'}}
    rows = []
    for index, original in enumerate(baseline['workloads']):
        if index in measured:
            rows.append(copy.deepcopy(measured[index]))
        else:
            assert 'error' in original['build'], 'Missing fixed workload'
            row = {k: original[k] for k in ['id', 'group', 'name', 'work', 'sha256', 'export', 'args', 'expected']}
            row.update(unavailable='unknown' if original['build'].get('interrupted') else 'not_remeasured',
                       previous_error=original['build']['error'], build={}, zx=[], clever=[])
            rows.append(row)
    matched = sum(medians(row, zx01=True, phases=True) is not None for row in measured.values())
    # Coverage follows all rows in the composed report. The follow-up subset
    # belongs in composition.remeasure and extension.remeasured_indices.
    report.update(schema=2, ziran=revision, baseline_sha256=digest(baseline_path), workloads=rows,
                  capture_scope=scope, attempted_indices=list(measured),
                  attempted=len(measured), matched=matched, unpaired=162-matched,
                  unknown=sum(row.get('unavailable') == 'unknown' for row in rows),
                  measured=max(row['measured'] for row in measured.values()))
    save(path, report)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inputs', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--cpu', type=int, default=31)
    parser.add_argument('--memory-mib', type=int, default=4096)
    parser.add_argument('--all', action='store_true',
                        help='Attempt all 162 original inputs; retain fixed65 and expanded76 checkpoints')
    parser.add_argument('--adapter-transition', action='store_true',
                        help='Verify the pinned December adapter update and record both source hashes')
    parser.add_argument('--external-calls', action='store_true',
                        help='With --all, use the real public-call host for both external-call fixtures')
    parser.add_argument('--reuse-frozen', type=Path,
                        help='Unfinished full162 work directory whose frozen inputs measure the remaining rows')
    parser.add_argument('--remeasure-errors', type=Path,
                        help='Completed verified full162 work directory whose errored rows are remeasured on frozen inputs with the current harness')
    parser.add_argument('--indices', type=lambda text: [int(i) for i in text.split(',')], default=[],
                        help='With --reuse-frozen or --remeasure-errors, a nonempty duplicate-free subset of the errored row indices')
    main(parser.parse_args())
