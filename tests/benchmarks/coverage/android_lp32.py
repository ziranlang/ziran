"""Compare LP32 Bionic exports on i686 and physical ARMv7, its two exporting ABIs."""

import argparse
import json
import os
from pathlib import Path
import platform
from statistics import median
import subprocess
import sys
import tempfile

DRIVER = Path(__file__).resolve()
ROOT = DRIVER.parents[3]
HERE = ROOT / 'tests/coverage/compatibility'
sys.path.insert(0, str(HERE))
from native import inventory
import ndk_behavior as behavior
import ndk_targets as targets
import ndk_time64
import ndk_pathparts

SAMPLES = 9
ABIS = [targets.X86, targets.ARM]
PROBES = {'time64': ndk_time64, 'pathparts': ndk_pathparts}
HEADERS = {ndk_time64: 'time64.h', ndk_pathparts: 'libgen.h'}


def reference(probe, tools, abi):
    if behavior.digest(tools / 'sysroot/usr/include' / HEADERS[probe]) != probe.HEADER:
        raise ValueError(f'Different Bionic {HEADERS[probe]} declarations')
    return behavior.reference_inputs(tools, probe, abi)


def identity(probe, pin, tools, source, arm):
    files = [source, arm, DRIVER, HERE / 'android-ndk.json', HERE / 'ndk_behavior.py',
             HERE / 'ndk_targets.py', HERE / 'native.py',
             *(Path(m.__file__) for m in (probe, *probe.INPUTS))]
    return dict(pin=pin['sha256'], header=probe.HEADER, archives=reference(probe, tools, targets.ARM),
                files={f.name: behavior.digest(f) for f in files})


def record(probe, path, pin, tools, source, arm):
    if path.exists():
        raise FileExistsError(path)
    before = identity(probe, pin, tools, source, arm)
    raw, times, device = targets.moto_runs(arm, SAMPLES)
    if before != identity(probe, pin, tools, source, arm) or device['api'] != 28:
        raise ValueError('ARMv7 inputs or device version changed')
    output = raw[targets.ARM]
    behavior.check_moto_results(probe, set(probe.groups()), probe.parse(output))
    with path.open('x') as stream:
        json.dump(dict(identity=before, output=output, device=device, samples_ns=times[targets.ARM]), stream)
    print(sum(map(len, probe.groups().values())), 'Moto checks, median ns including USB',
          median(times[targets.ARM]), 'receipt', behavior.digest(path))


def host_runs(x86, image, native, samples):
    # Enter a private PID namespace before the warmup. Bionic LP32 mutexes
    # require small process IDs. Namespace setup is outside the measurements.
    command = ['unshare', '--user', '--map-current-user', '--pid', '--fork', sys.executable,
               '-B', DRIVER, '--launch', str(samples), x86, image, native]
    return json.loads(subprocess.check_output(command, text=True, cwd=image.parent,
                                              env=dict(os.environ, TZ='UTC0'), timeout=180))


def compare(probe, path, pin, tools, source, arm, samples):
    image, binary = source.with_suffix('.zx'), source.with_suffix('')
    headers = ROOT / 'src/compiler/frontends/c99/include'
    files = (behavior.COMPILER, behavior.RUNNER, ROOT / 'src/zx/compiled_main.c',
             HERE / 'ndk_conversions.py', HERE / 'ndk_stdio.py', HERE / 'ndk_process.py')

    def fingerprint():
        captured = identity(probe, pin, tools, source, arm)
        hashes = dict(captured['files'])
        hashes.update({p.name: behavior.digest(p) for p in files})
        hashes.update({str(p.relative_to(headers)): behavior.digest(p) for p in headers.rglob('*.h')})
        hashes.update({name: behavior.digest(ROOT / name) for name in (
            'modules/math/ziran_bessel.h', 'modules/bytes/ziran_bytes.h', *probe.MODULE_INPUTS)})
        hashes.update({abi: reference(probe, tools, abi) for abi in ABIS})
        hashes['ndk/' + HEADERS[probe]] = probe.HEADER
        return captured, hashes, behavior.digest(path) if path else None

    before, inputs, receipt = fingerprint()
    x86 = targets.build(tools, targets.X86, source, set(probe.groups()))
    behavior.command(behavior.COMPILER, 'source', source, '-o', image)
    behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', binary)
    artifacts = {p.name: behavior.digest(p) for p in (source, image, binary, x86, arm)}
    raw, times = host_runs(x86, image, binary, samples)
    device = None
    if path:
        phone, elapsed, device = behavior.read_moto(path, before, SAMPLES)
        if device['api'] != 28:
            raise ValueError('Expected the API 28 Moto')
        raw.update(phone)
        times.update(elapsed)
    if not samples:
        raw['portable'] = subprocess.check_output(['node', ROOT / 'tests/coverage/portable.ts', image],
                                                   text=True, timeout=60)
    checks = probe.groups()
    outputs = {k: probe.parse(v) for k, v in raw.items()}
    for key, output in outputs.items():
        if any(values != [1] * len(checks[name]) for name, values in output.items()):
            raise ValueError(f'Failed LP32 checks on {key}')
    # Portable is an additional untimed gate, outside the two benchmark executors.
    outputs.pop('portable', None)
    rows = behavior.compare_checks(pin, outputs, ABIS if path else [targets.X86], checks, probe.LIBRARIES)
    if ((before, inputs, receipt) != fingerprint() or
            any(behavior.digest(source.parent / name) != value for name, value in artifacts.items())):
        raise ValueError('LP32 inputs or artifacts changed during comparison')
    rows = [row for row in rows if row['status'] != 'untested']
    if not path:
        print(len(rows), 'i686 entries matched ZX, native and portable. ARM link verified only.')
        return
    artifacts['moto_capture'] = receipt
    report = {k: v for k, v in pin.items() if k != 'symbols'}
    remaining = pin['total'] - len(rows)
    report.update(verified=len(rows), failed=0, untested=remaining, missing=remaining, abis=ABIS,
                  inputs=inputs, artifacts=artifacts, device=device,
                  scope='Static API 35 LP32 Bionic exports on i686 and physical ARMv7 compared with ZX and native on Linux x86-64.')
    return report, rows, times


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--suite', choices=PROBES, default='time64')
    arm = parser.add_mutually_exclusive_group()
    arm.add_argument('--record-moto', type=Path)
    arm.add_argument('--use-moto', type=Path)
    parser.add_argument('--report', type=Path, help='Measure host timings and save paired coverage and benchmark files')
    args = parser.parse_args()
    if args.report and not args.use_moto:
        parser.error('--report needs matching physical measurements via --use-moto')
    if platform.system() != 'Linux' or platform.machine() != 'x86_64':
        parser.error('Expected Linux x86-64 with IA32 execution')
    probe = PROBES[args.suite]
    output = DRIVER.with_name(f'android-ndk-{args.suite}.json')
    if args.report:
        if args.report.exists() or output.exists() or args.report.resolve() == output:
            raise FileExistsError('Existing or overlapping LP32 results')
        behavior.command('make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run', 'build/zx-modules.so')
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    with tempfile.TemporaryDirectory(prefix='ndk-lp32-') as directory:
        source = Path(directory) / 'calls.c'
        source.write_text(probe.program())
        reference(probe, tools, targets.ARM)
        arm = targets.build(tools, targets.ARM, source, set(probe.groups()))
        if args.record_moto:
            return record(probe, args.record_moto, pin, tools, source, arm)
        result = compare(probe, args.use_moto, pin, tools, source, arm, SAMPLES if args.report else 0)
        if not result:
            return
        report, rows, times = result
        count = sum(len(row['arguments']) for row in rows)
        if not args.report:
            print(count, 'ABI checks passed, no host timings or coverage saved')
            return
        medians = {k: median(v) for k, v in times.items()}
        benchmark = dict(report, cases=count, host=platform.platform(),
                         metric='Launch to exit including stdout, one warmup then nine rotating rounds. '
                                'ARMv7 measured separately including USB ADB transport',
                         benchmark=dict(samples_ns=times, median_ns=medians))
        with args.report.open('x') as stream:
            json.dump(dict(report, results=rows), stream, separators=(',', ':'))
            stream.write('\n')
        with output.open('x') as stream:
            json.dump(benchmark, stream, indent=2)
            stream.write('\n')
        print(count, 'checks, median ns', medians)


if __name__ == '__main__':
    if sys.argv[1:2] == ['--launch']:
        _, _, count, x86, image, native = sys.argv
        print(json.dumps(targets.launches({targets.X86: [x86], 'zx': [behavior.RUNNER, image],
                                           'native': [native]}, int(count))))
    else:
        main()
