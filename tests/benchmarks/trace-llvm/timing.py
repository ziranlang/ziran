"""Frozen Map differential/timing campaign; use desktop_run and the shared lock.

Build timing.c against the frozen loop ABI. --abi-only --harness PLANNED verifies
real delegation without a performance cohort. --diagnostic-only checks fixtures
without timing samples. The normal campaign retains native-admission failures
and runs seven alternating pairs, with the uninstrumented real plugin. Entry
spans are separate diagnostics: no compile_ns subtraction or steady-state claim.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import resource
import shutil
import statistics
import struct
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
FIXTURES = ('map_aliases.js', 'map_methods.js')
TOOLS = ('ziran-compile', 'ziran-run', 'libzxguest.so', 'zx-modules.so')
PROFILE = re.compile(rb'ZX01 LLVM JIT attempts=(\d+) compiled=(\d+) bytes=(\d+) '
                     rb'compile_ns=(\d+) entries=(\d+) iterations=(\d+)\n')
KEYS = ('attempts', 'compiled', 'bytes', 'compile_ns', 'entries', 'iterations')
TIMING = b'ZX01 LLVM ENTRY TIMING '


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def diagnostics(stderr, profile=False, timing=False):
    result = {}
    for line in stderr.splitlines(keepends=True):
        match = PROFILE.fullmatch(line)
        if match and profile and 'profile' not in result:
            result['profile'] = dict(zip(KEYS, map(int, match.groups())))
        elif timing and line.startswith(TIMING) and 'entry_timing' not in result:
            data = json.loads(line[len(TIMING):])
            if data.get('schema') != 1 or not 0 <= data.get('slots', -1) <= 64:
                raise RuntimeError('Invalid entry timing schema/slot count')
            rows = data.get('by_slot', [])
            if len(rows) != data['slots'] or [row['slot'] for row in rows] != list(range(len(rows))):
                raise RuntimeError('Invalid immutable entry timing slots')
            for key in ('entries', 'iterations', 'entry_ns'):
                if any(type(row.get(key)) is not int or row[key] < 0 for row in rows):
                    raise RuntimeError('Invalid entry timing counter')
                if data.get(key) != sum(row[key] for row in rows):
                    raise RuntimeError('Entry timing total differs from slots')
            result['entry_timing'] = data
        else:
            raise RuntimeError(f'Unexpected diagnostics: {line[:200]!r}')
    if ('profile' in result) != profile or ('entry_timing' in result) != timing:
        raise RuntimeError('Missing requested diagnostic record')
    if profile and timing:
        for key in ('entries', 'iterations'):
            if result['profile'][key] != result['entry_timing'][key]:
                raise RuntimeError(f'Actual entry timing differs from runtime {key}')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', type=Path, required=True)
    parser.add_argument('--candidate', type=Path, required=True)
    parser.add_argument('--wrapper', type=Path, required=True)
    parser.add_argument('--root', type=Path, default=Path.cwd())
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--node', default='node')
    parser.add_argument('--harness', type=Path)
    parser.add_argument('--reference-input', type=Path, action='append', default=[])
    parser.add_argument('--dso', type=Path, action='append', default=[],
                        help='Hash resolved shared libraries before/after, without copying or per-sample I/O')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--abi-only', action='store_true')
    mode.add_argument('--diagnostic-only', action='store_true')
    args = parser.parse_args()
    if args.abi_only and not args.harness:
        parser.error('--abi-only requires --harness')
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    frozen = output / 'frozen'
    frozen.mkdir()
    origins, copies = {}, {}
    errors = []
    report = {
        'pass': False, 'errors': errors, 'origins': origins, 'frozen': copies,
        'cohort_samples_per_boundary': 7, 'cohort_ran': False,
        'clock': 'CLOCK_MONOTONIC entry spans; perf_counter_ns complete launch-to-exit',
        'entry_scope': 'actual generated calls only; excludes host guards/lookups, '
                       'portable work, compilation and counter bookkeeping; '
                       'includes unadjusted clock/call measurement overhead',
        'compile_ns_subtracted': False, 'cases': {}, 'abi': {},
        'node_virtual_address_cap': False,
        'cpu_affinity': sorted(os.sched_getaffinity(0)),
        'memory_allowance_bytes': 4 * 1024**3, 'memory_headroom_bytes': 2 * 1024**3,
    }

    def freeze(path, destination):
        path = path.resolve()
        before = digest(path)
        origins[str(path)] = before
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, destination)
        if digest(destination) != before or digest(path) != before:
            raise RuntimeError(f'Input changed while freezing: {path}')
        copies[str(destination)] = before
        return destination

    def verify():
        for paths in (origins, copies):
            for path, expected in paths.items():
                if digest(Path(path)) != expected:
                    raise RuntimeError(f'Frozen/input hash changed: {path}')

    env = os.environ.copy()
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                'ZIRAN_EXECUTION_PROFILE', 'ZIRAN_HEAP_PROFILE', 'ZIRAN_CPU_PROFILE',
                'ZIRAN_ZX01_TRAIN', 'ZIRAN_ZX01_PROFILE', 'ZIRAN_ZX01_JIT',
                'ZIRAN_ZX01_LLVM', 'ZIRAN_ZX01_TIMING_LLVM'):
        env.pop(key, None)
    env['HARMONY_DESKTOP_RECOVERY'] = '0'
    env['ZIRAN_ROOT'] = str(args.root.resolve())

    def run(command, active, directory, label):
        verify()
        # Capture complete output; output comparison and hashing are outside the
        # measured interval. No sleep, readiness forcing or workload warm-up.
        start = time.perf_counter_ns()
        result = subprocess.run([str(x) for x in command], env=active,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=180)
        elapsed = time.perf_counter_ns() - start
        (directory / (label + '.stdout')).write_bytes(result.stdout)
        (directory / (label + '.stderr')).write_bytes(result.stderr)
        verify()
        if result.returncode:
            raise RuntimeError(f'{label} exited {result.returncode}; see {directory}')
        return result, elapsed

    def environment(boundary, mode, instrumented=False):
        active = env.copy()
        active['ZIRAN_ZX01_JIT'] = mode
        active['ZIRAN_ZX01_LLVM'] = str(wrapper if instrumented else
                                      binaries[boundary]['libzxguest.so'])
        if instrumented:
            active['ZIRAN_ZX01_TIMING_LLVM'] = str(binaries[boundary]['libzxguest.so'])
        return active

    try:
        report['dsos_before'] = {str(p.resolve()): digest(p.resolve()) for p in args.dso}
        report['available_memory_bytes'] = next(int(line.split()[1]) * 1024
                                                for line in Path('/proc/meminfo').read_text().splitlines()
                                                if line.startswith('MemAvailable:'))
        if report['available_memory_bytes'] < 6 * 1024**3:
            raise RuntimeError('Insufficient available memory for 4 GiB allowance plus 2 GiB headroom')
        origins[str(Path(sys.executable).resolve())] = digest(Path(sys.executable).resolve())
        freeze(Path(__file__), frozen / 'source' / 'timing.py')
        freeze(HERE / 'timing.c', frozen / 'source' / 'timing.c')
        sources = {name: freeze(HERE / name, frozen / 'source' / name) for name in FIXTURES}
        wrapper = freeze(args.wrapper, frozen / 'entry-timing.so')
        binaries = {name: {tool: freeze(directory / tool, frozen / name / tool)
                           for tool in TOOLS}
                    for name, directory in (('baseline', args.baseline), ('candidate', args.candidate))}
        for index, path in enumerate(args.reference_input):
            freeze(path, frozen / 'inputs' / f'{index}-{path.name}')
        if args.harness:
            harness = freeze(args.harness, frozen / 'planned')
            for boundary in binaries:
                work = output / ('abi-' + boundary)
                work.mkdir()
                normal, _ = run([harness], environment(boundary, '1'), work, 'actual')
                diagnostics(normal.stderr)
                measured, _ = run([harness], environment(boundary, '1', True), work, 'delegated')
                data = diagnostics(measured.stderr, timing=True)['entry_timing']
                assertions = json.loads(normal.stdout)
                if (normal.stdout != measured.stdout or not assertions.get('pass') or
                        data['entries'] != assertions['native_entries'] or
                        not data['iterations'] or not data['entry_ns']):
                    raise RuntimeError('Real ABI delegation changed output or lost actual entries')
                report['abi'][boundary] = {'pass': True, 'assertions': assertions,
                                          'entry_timing': data,
                                          'stdout_sha256': hashlib.sha256(normal.stdout).hexdigest()}
        if not args.abi_only:
            node = shutil.which(args.node)
            if not node:
                raise RuntimeError('Actual Node reference is required')
            origins[str(Path(node).resolve())] = digest(Path(node).resolve())
            for name, source in sources.items():
                case = report['cases'][name] = {'boundaries': {}, 'samples': []}
                work = output / name
                work.mkdir()
                text = source.read_text()
                prefix = 'import { print } from "ziran";'
                if not text.startswith(prefix):
                    raise RuntimeError('Unexpected import; refusing to alter reference semantics')
                reference = work / 'reference.mjs'
                reference.write_text('const print = (...args) => console.log(...args);' + text[len(prefix):])
                copies[str(reference)] = digest(reference)
                expected = run([node, reference], env, work, 'node')[0].stdout
                if not expected.strip():
                    raise RuntimeError('Empty actual Node output')
                case['stdout_sha256'] = hashlib.sha256(expected).hexdigest()
                images = {}
                case_error_start = len(errors)
                for boundary, tools in binaries.items():
                    directory = work / boundary
                    directory.mkdir()
                    image = directory / 'case.zx'
                    run([tools['ziran-compile'], 'build', source, '--target', 'zx', '-o', image],
                        env, directory, 'compile')
                    with image.open('rb') as stream:
                        magic, rev, size, reserved = struct.unpack('<4sIII', stream.read(16))
                        if (magic != b'ZX01' or rev not in (1, 2) or
                                size != image.stat().st_size or reserved != 0):
                            raise RuntimeError('Invalid current ZX01 image')
                    copies[str(image)] = digest(image)
                    images[boundary] = image
                    detail = case['boundaries'][boundary] = {'image_sha256': digest(image)}
                    for mode, jit, instrumented in (('portable', '0', False),
                                                    ('profile', 'profile', False),
                                                    ('instrumented', 'profile', True)):
                        result, _ = run([tools['ziran-run'], image],
                                        environment(boundary, jit, instrumented), directory, mode)
                        equal = result.stdout == expected
                        detail[mode] = diagnostics(result.stderr, profile=jit == 'profile',
                                                   timing=instrumented)
                        detail[mode]['stdout_match'] = equal
                        if not equal:
                            errors.append(f'{name}/{boundary}/{mode}: output differs from Node')
                    detail['native_entered'] = all(
                        detail[mode]['profile'][key] > 0
                        for mode in ('profile', 'instrumented')
                        for key in ('compiled', 'entries', 'iterations'))
                    if boundary == 'candidate' and not detail['native_entered']:
                        errors.append(f'{name}/candidate: required native execution missing')
                if len({digest(image) for image in images.values()}) != 1:
                    raise RuntimeError('Frozen boundaries produced different images from the same source')
                semantic_match = all(detail[mode]['stdout_match']
                                     for detail in case['boundaries'].values()
                                     for mode in ('portable', 'profile', 'instrumented'))
                if not args.diagnostic_only and semantic_match:
                    # Alternate which boundary runs first, retaining paired
                    # order and every complete launch-to-exit sample.
                    for index in range(7):
                        order = ('baseline', 'candidate') if index % 2 == 0 else ('candidate', 'baseline')
                        for boundary in order:
                            result, elapsed = run([binaries[boundary]['ziran-run'], images[boundary]],
                                                  environment(boundary, '1'), work / boundary,
                                                  f'sample-{index}')
                            diagnostics(result.stderr)
                            if result.stdout != expected:
                                raise RuntimeError('Measured run differs from exact Node output')
                            case['samples'].append({'pair': index, 'boundary': boundary,
                                                    'launch_to_exit_ns': elapsed})
                    medians = {boundary: statistics.median(
                        row['launch_to_exit_ns'] for row in case['samples']
                        if row['boundary'] == boundary) for boundary in binaries}
                    case['medians_ns'] = medians
                    case['candidate_over_baseline'] = medians['candidate'] / medians['baseline']
                    case['cold_regression'] = medians['candidate'] > medians['baseline']
                    report['cohort_ran'] = True
                case['errors'] = errors[case_error_start:]
                case['pass'] = not case['errors']
                print(name + ': ' + ('PASS' if case['pass'] else 'FAIL'), flush=True)
        verify()
        report['pass'] = not errors
    except Exception as error:
        report['exception'] = str(error)
        raise
    finally:
        report['max_child_rss_kib'] = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
        if report['max_child_rss_kib'] * 1024 > report['memory_allowance_bytes']:
            errors.append('Measured child memory exceeded the 4 GiB allowance')
            report['pass'] = False
        report['dsos_after'] = {str(p.resolve()): digest(p.resolve()) for p in args.dso}
        if report['dsos_after'] != report.get('dsos_before', {}):
            report['pass'] = False
            report['dso_mutation'] = True
        report['origins_after'] = {path: digest(Path(path)) for path in origins}
        report['frozen_after'] = {path: digest(Path(path)) for path in copies}
        if report['origins_after'] != origins or report['frozen_after'] != copies:
            report['pass'] = False
            report['input_mutation'] = True
        (output / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    if not report['pass']:
        raise RuntimeError('; '.join(errors) or 'Input mutation')


if __name__ == '__main__':
    main()
