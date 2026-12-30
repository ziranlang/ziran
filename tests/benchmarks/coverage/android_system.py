"""Measure Android system library calls with an independently captured ARMv7 reference."""

import argparse
import json
from pathlib import Path
import platform
from statistics import median
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
COMPAT = HERE.parents[1] / 'coverage/compatibility'
sys.path.insert(0, str(COMPAT))
from native import inventory
import ndk_behavior as behavior
import ndk_configmatch_reference
import ndk_datasource_reference
import ndk_extractor_reference
import ndk_g711_reference
import ndk_hardwarebuffer_reference
import ndk_imagereader_reference
import ndk_nnapi_reference
import ndk_looper_reference
import ndk_mediaformat_reference
import ndk_obb_reference
import ndk_sharedmem_reference
import ndk_targets as targets

REFERENCES = {'configmatch': ndk_configmatch_reference, 'datasource': ndk_datasource_reference,
              'extractor': ndk_extractor_reference, 'g711': ndk_g711_reference,
              'mediaformat': ndk_mediaformat_reference, 'looper': ndk_looper_reference,
              'sharedmem': ndk_sharedmem_reference, 'obb': ndk_obb_reference,
              'hardwarebuffer': ndk_hardwarebuffer_reference, 'imagereader': ndk_imagereader_reference,
              'nnapi': ndk_nnapi_reference}
ARM = targets.ARM
SAMPLES = 9


def check_library(ref):
    if hasattr(ref, 'LINK_STUBS'):
        ref.api28.system_hashes(ref.BINDINGS, ref.LIBRARIES)
        return
    with (Path.home() / '.cache/harmony/moto.lock').open('a') as lock:
        targets.lock_device(lock)
        fields = subprocess.check_output(['adb', '-s', 'ZE2223BQZT', 'shell', 'sha256sum', ref.LIBRARY],
                                         timeout=15, text=True).split()
    if fields != [ref.SYSTEM_API_28, ref.LIBRARY]:
        raise ValueError(f'Unexpected system library: {ref.LIBRARY}')


def inputs(ref, pin, exe):
    files = [Path(__file__), COMPAT / 'native.py', COMPAT / 'android-ndk.json', Path(behavior.__file__),
             Path(targets.__file__), Path(ref.__file__), Path(ref.probe.__file__),
             *(Path(module.__file__) for module in (*ref.probe.INPUTS, *getattr(ref, 'INPUTS', ())))]
    return dict(pin=pin['sha256'], source=behavior.digest(exe.with_suffix('.c')), binary=behavior.digest(exe),
                reference=ref.REFERENCE_INPUTS, files={path.name: behavior.digest(path) for path in files})


def capture(ref, pin, exe, path):
    if path.exists():
        raise FileExistsError(path)
    identity = inputs(ref, pin, exe)
    check_library(ref)
    raw, elapsed, device = targets.moto_runs(exe, SAMPLES)
    check_library(ref)
    if device['api'] != 28 or inputs(ref, pin, exe) != identity:
        raise ValueError('Device or inputs changed during the reference run')
    count = ref.validate(raw[ARM])
    with path.open('x') as stream:
        json.dump(dict(identity=identity, device=device, output=raw[ARM], samples_ns=elapsed[ARM]), stream)
    print(count, 'Moto checks, median ns including USB', median(elapsed[ARM]), 'receipt', behavior.digest(path))


def host_inputs(identity, probe):
    headers = behavior.ROOT / 'src/compiler/frontends/c99/include'
    digests = dict(identity['files'])
    for path in (behavior.COMPILER, behavior.RUNNER, behavior.ROOT / 'src/zx/compiled_main.c',
                 COMPAT / 'ndk_conversions.py', COMPAT / 'ndk_process.py', COMPAT / 'ndk_stdio.py'):
        digests[path.name] = behavior.digest(path)
    digests.update({str(p.relative_to(headers)): behavior.digest(p) for p in headers.rglob('*.h')})
    digests.update({name: behavior.digest(behavior.ROOT / name) for name in getattr(probe, 'MODULE_INPUTS', ())})
    digests[ARM] = identity['reference']
    return digests


def compare(ref, pin, exe, path, samples):
    identity = inputs(ref, pin, exe)
    receipt = behavior.digest(path)
    raw, times, device = behavior.read_moto(path, identity, SAMPLES)
    if device['api'] != 28 or receipt != behavior.digest(path):
        raise ValueError('Invalid physical reference or receipt changed')
    ref.validate(raw[ARM])
    before = host_inputs(identity, ref.probe)
    src, image, binary = (exe.parent / f'calls{ext}' for ext in ('.c', '.zx', ''))
    src.write_text(ref.probe.program())
    behavior.command(behavior.COMPILER, 'source', src, '-o', image)
    behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', binary)
    outputs, durations = targets.launches({'zx': [behavior.RUNNER, image], 'native': [binary]}, samples)
    if inputs(ref, pin, exe) != identity or before != host_inputs(identity, ref.probe):
        raise ValueError('System library benchmark inputs changed')
    raw.update(outputs)
    times.update(durations)
    probe = ref.probe
    rows = behavior.compare_checks(pin, {k: probe.parse(text) for k, text in raw.items()},
                                   [ARM], probe.groups(), probe.LIBRARIES)
    measured = [row for row in rows if row['status'] != 'untested']
    if len(measured) != len(probe.groups()) or any(row['status'] != 'pass' for row in measured):
        raise ValueError('Guest results disagree with Android, refusing to save timings')
    artifacts = {p.name: behavior.digest(p) for p in (src, image, binary, exe.with_suffix('.c'))}
    artifacts.update({ARM: identity['binary'], 'moto_capture': receipt})
    report = {key: value for key, value in pin.items() if key != 'symbols'}
    remaining = len(rows) - len(measured)
    libraries = ', '.join(sorted(set(probe.LIBRARIES.values())))
    report.update(inputs=before, artifacts=artifacts, abis=[ARM], device=device, verified=len(measured),
                  failed=0, untested=remaining, missing=remaining,
                  scope=f'{libraries} on physical ARMv7 API 28 compared with ZX and native on Linux x86-64.')
    return report, measured, times


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('program', choices=REFERENCES)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('--record-moto', type=Path)
    source.add_argument('--use-moto', type=Path)
    parser.add_argument('--report', type=Path, help='Time the host and write paired results')
    args = parser.parse_args()
    if args.record_moto and args.report:
        parser.error('Host measurements are required to write a report')
    if platform.system() != 'Linux' or platform.machine() != 'x86_64':
        parser.error('Expected Linux x86-64')
    ref = REFERENCES[args.program]
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-system-') as scratch:
        exe = ref.build(ref.toolchain(pin), Path(scratch), pin)
        if args.record_moto:
            capture(ref, pin, exe, args.record_moto)
            return
        output = HERE / f'android-ndk-{args.program}.json'
        if args.report:
            if output.exists() or args.report.exists():
                raise FileExistsError('Existing system library measurements')
            behavior.command('make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run')
        report, rows, times = compare(ref, pin, exe, args.use_moto, SAMPLES if args.report else 0)
        cases = sum(len(row['arguments']) for row in rows)
        if not args.report:
            print(cases, 'checks passed, no host timings or coverage saved')
            return
        medians = {key: median(values) for key, values in times.items()}
        benchmark = dict(report, cases=cases, host=platform.platform(),
                         metric='Launch to exit including stdout, one warmup then nine rotating rounds. '
                                'ARMv7 measured separately including USB ADB transport',
                         benchmark=dict(samples_ns=times, median_ns=medians))
        with args.report.open('x') as stream:
            json.dump(dict(report, results=rows), stream, separators=(',', ':'))
            stream.write('\n')
        with output.open('x') as stream:
            json.dump(benchmark, stream, indent=2)
            stream.write('\n')
        print(cases, 'checks, median ns', medians)


if __name__ == '__main__':
    main()
