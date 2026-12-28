"""Capture Moto libandroid resource qualifiers and compare the matching host programs."""

import argparse
import json
import os
from pathlib import Path
import platform
import re
from statistics import median
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
COMPAT = HERE.parents[1] / 'coverage/compatibility'
sys.path.insert(0, str(COMPAT))
from native import inventory
import ndk_behavior as behavior
import ndk_qualifiers as probe
import ndk_qualifiers_reference as reference
import ndk_targets as targets

ARM = targets.ARM
LIBRARY = reference.LIBRARY
SAMPLES = 9


def library_hash():
    # Hash the system file outside the timed launches. The executable checks
    # the resolved address of every function against this path on every run.
    with (Path.home() / '.cache/harmony/moto.lock').open('a') as lock:
        targets.lock_device(lock)
        text = subprocess.check_output(['adb', '-s', 'ZE2223BQZT', 'shell', 'sha256sum', LIBRARY],
                                       text=True, timeout=15)
    fields = text.split()
    if len(fields) != 2 or fields[1] != LIBRARY or not re.fullmatch('[0-9a-f]{64}', fields[0]):
        raise ValueError('Invalid Android system library fingerprint')
    if fields[0] != reference.SYSTEM_API_28:
        raise ValueError('The Moto system libandroid.so build has changed')
    return fields[0]


def device_inputs(pin, root, exe):
    paths = [Path(__file__), COMPAT / 'native.py', COMPAT / 'android-ndk.json',
             Path(targets.__file__), Path(behavior.__file__), Path(reference.__file__),
             Path(probe.__file__), *(Path(module.__file__) for module in probe.INPUTS)]
    return dict(pin=pin['sha256'], source=behavior.digest(root / 'qualifiers.c'),
                binary=behavior.digest(exe), header=reference.HEADER, stub=reference.LINK_API_28,
                files={path.name: behavior.digest(path) for path in paths})


def record(path, pin, root, exe):
    if path.exists():
        raise FileExistsError(path)
    identity = device_inputs(pin, root, exe)
    library = library_hash()
    outputs, times, device = targets.moto_runs(exe, SAMPLES)
    if device['api'] != 28 or library_hash() != library or device_inputs(pin, root, exe) != identity:
        raise ValueError('Physical API level or device inputs changed')
    count = reference.validate(outputs[ARM], probe.SUITES)
    payload = dict(identity=identity, output=outputs[ARM], samples_ns=times[ARM], device=device,
                   library_sha256=library)
    with path.open('x') as stream:
        json.dump(payload, stream)
    print(count, 'device checks, median ns including USB', median(times[ARM]), 'libandroid', library)


def host_inputs(identity):
    headers = behavior.ROOT / 'src/compiler/frontends/c99/include'
    hashes = dict(identity['files'])
    for path in (behavior.COMPILER, behavior.RUNNER, behavior.ROOT / 'src/zx/compiled_main.c',
                 COMPAT / 'ndk_conversions.py', COMPAT / 'ndk_process.py', COMPAT / 'ndk_stdio.py'):
        hashes[path.name] = behavior.digest(path)
    hashes.update({str(path.relative_to(headers)): behavior.digest(path) for path in headers.rglob('*.h')})
    hashes[ARM] = dict(reference.REFERENCE_INPUTS)
    return hashes


def compare(path, pin, root, exe, samples):
    identity = device_inputs(pin, root, exe)
    receipt = behavior.digest(path)
    library = json.loads(path.read_text())['library_sha256']
    raw, timings, device = behavior.read_moto(path, identity, SAMPLES)
    if receipt != behavior.digest(path):
        raise ValueError('Device receipt changed while reading it')
    if device['api'] != 28 or library != reference.SYSTEM_API_28:
        raise ValueError('Invalid API 28 system library identity')
    reference.validate(raw[ARM], probe.SUITES)
    before = host_inputs(identity)
    source, image, native = (root / f'calls{ext}' for ext in ('.c', '.zx', ''))
    source.write_text(probe.program())
    behavior.command(behavior.COMPILER, 'source', source, '-o', image)
    behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
    outputs, times = targets.launches({'zx': [behavior.RUNNER, image], 'native': [native]}, samples)
    raw.update(outputs)
    timings.update(times)
    if identity != device_inputs(pin, root, exe) or before != host_inputs(identity):
        raise ValueError('Changed inputs during resource qualifier measurement')
    rows = behavior.compare_checks(pin, {k: probe.parse(text) for k, text in raw.items()},
                                   [ARM], probe.groups(), probe.LIBRARIES)
    tested = [row for row in rows if row['status'] != 'untested']
    if len(tested) != len(probe.groups()) or any(row['status'] != 'pass' for row in tested):
        raise ValueError('Resource configuration mismatch, refusing to save timings')
    report = {k: v for k, v in pin.items() if k != 'symbols'}
    artifacts = {p.name: behavior.digest(p) for p in (source, image, native, root / 'qualifiers.c')}
    artifacts[ARM] = behavior.digest(exe)
    artifacts['moto_capture'] = receipt
    report.update(inputs=before, artifacts=artifacts, abis=[ARM], device=device,
                  verified=len(tested), failed=0, untested=len(rows) - len(tested), missing=len(rows) - len(tested),
                  scope='System libandroid.so on physical ARMv7 API 28 compared with ZX and native on Linux x86-64.')
    return report, tested, timings


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('--record-moto', type=Path)
    source.add_argument('--use-moto', type=Path)
    parser.add_argument('--report', type=Path, help='Run nine host samples and save evidence and benchmark')
    args = parser.parse_args()
    if args.record_moto and args.report:
        parser.error('A physical reference alone cannot produce coverage')
    if platform.system() != 'Linux' or platform.machine() != 'x86_64':
        parser.error('Expected Linux x86-64')
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    with tempfile.TemporaryDirectory(prefix='ndk-qualifiers-') as scratch:
        root = Path(scratch)
        exe = reference.build(tools, root, pin)
        if args.record_moto:
            record(args.record_moto, pin, root, exe)
            return
        output = HERE / 'android-ndk-qualifiers.json'
        if args.report:
            if output.exists() or args.report.exists():
                raise FileExistsError('Resource configuration results already exist')
            behavior.command('make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run')
        report, rows, timings = compare(args.use_moto, pin, root, exe, SAMPLES if args.report else 0)
        cases = sum(len(row['arguments']) for row in rows)
        if not args.report:
            print(cases, 'checks passed, no host timings or coverage saved')
            return
        measured = dict(report, cases=cases, host=platform.platform(),
                        metric='Launch to exit including stdout, one warmup then nine rotating rounds. '
                               'ARMv7 measured separately including USB ADB transport',
                        benchmark=dict(samples_ns=timings, median_ns={k: median(v) for k, v in timings.items()}))
        with args.report.open('x') as stream:
            json.dump(dict(report, results=rows), stream, separators=(',', ':'))
            stream.write('\n')
        with output.open('x') as stream:
            json.dump(measured, stream, indent=2)
            stream.write('\n')
        print(cases, 'checks, median ns', measured['benchmark']['median_ns'])


if __name__ == '__main__':
    main()
