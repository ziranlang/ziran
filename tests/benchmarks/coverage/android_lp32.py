"""Compare LP32 Bionic exports on each ABI that provides them."""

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
import ndk_aeabi
import ndk_armatomics
import ndk_time64
import ndk_pathparts
import ndk_pagealloc
import ndk_rawcalls
import ndk_rawsignals
import ndk_rawactions
import ndk_rawmapping
import ndk_rawsockets
import ndk_rawconnect
import ndk_rawcreate
import ndk_rawtimers
import ndk_rawaffinity
import ndk_rawcpu
import ndk_lp32locks
import ndk_rawadvice
import ndk_rawfds
import ndk_rawwaits

SAMPLES = 9
PROBES = {'time64': ndk_time64, 'pathparts': ndk_pathparts,
          'pagealloc': ndk_pagealloc, 'rawcalls': ndk_rawcalls,
          'rawsignals': ndk_rawsignals, 'rawsockets': ndk_rawsockets,
          'rawactions': ndk_rawactions, 'rawmapping': ndk_rawmapping,
          'rawconnect': ndk_rawconnect, 'rawcreate': ndk_rawcreate,
          'rawaffinity': ndk_rawaffinity, 'rawtimers': ndk_rawtimers, 'rawcpu': ndk_rawcpu,
          'lp32locks': ndk_lp32locks, 'rawadvice': ndk_rawadvice,
          'rawwaits': ndk_rawwaits, 'rawfds': ndk_rawfds, 'aeabi': ndk_aeabi,
          'armatomics': ndk_armatomics}
HEADERS = {ndk_time64: 'time64.h', ndk_pathparts: 'libgen.h'}


def reference_abis(probe):
    if probe in (ndk_aeabi, ndk_armatomics):
        return [targets.ARM]
    if probe is ndk_rawadvice:
        return [targets.X86]
    if probe in PROBES.values():
        return [targets.X86, targets.ARM]
    raise ValueError('Unknown LP32 probe')


def reference(probe, tools, abi):
    if abi not in reference_abis(probe):
        raise ValueError(f'No {probe.__name__} exports on {abi}')
    if probe in HEADERS and behavior.digest(tools / 'sysroot/usr/include' / HEADERS[probe]) != probe.HEADER:
        raise ValueError(f'Different Bionic {HEADERS[probe]} declarations')
    return behavior.reference_inputs(tools, probe, abi)


def identity(probe, pin, tools, source, arm):
    files = [source, DRIVER, HERE / 'android-ndk.json', HERE / 'ndk_behavior.py',
             HERE / 'ndk_targets.py', HERE / 'native.py',
             *(Path(m.__file__) for m in (probe, *probe.INPUTS))]
    if arm is not None:
        files.append(arm)
    abi = targets.ARM if arm is not None else targets.X86
    return dict(pin=pin['sha256'], header=getattr(probe, 'HEADER', None), archives=reference(probe, tools, abi),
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


def host_runs(references, image, native, samples):
    # Enter a private PID namespace before the warmup. Bionic LP32 mutexes
    # require small process IDs. Namespace setup is outside the measurements.
    command = ['unshare', '--user', '--map-current-user', '--pid', '--fork', sys.executable,
               '-B', DRIVER, '--launch', str(samples), image, native, *references]
    return json.loads(subprocess.check_output(command, text=True, cwd=image.parent,
                                              env=dict(os.environ, TZ='UTC0'), timeout=180))


def compare(probe, path, pin, tools, source, arm, samples):
    abis = reference_abis(probe)
    if (targets.ARM in abis) != (arm is not None) or (path and arm is None):
        raise ValueError('LP32 reference ABI mismatch')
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
        hashes.update({abi: reference(probe, tools, abi) for abi in abis})
        if probe in HEADERS:
            hashes['ndk/' + HEADERS[probe]] = probe.HEADER
        return captured, hashes, behavior.digest(path) if path else None

    before, inputs, receipt = fingerprint()
    hosts = [targets.build(tools, abi, source, set(probe.groups())) for abi in abis if abi in targets.HOST]
    behavior.command(behavior.COMPILER, 'source', source, '-o', image)
    behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', binary)
    artifacts = {p.name: behavior.digest(p) for p in (source, image, binary, *hosts, arm) if p is not None}
    raw, times = host_runs(hosts, image, binary, samples)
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
        failures = [(name, label) for name, cases in checks.items()
                    for label, passed in zip(cases, output[name], strict=True) if passed != 1]
        if failures:
            raise ValueError(f'Failed LP32 checks on {key}: {failures}')
    # Portable is an additional untimed gate, outside the two benchmark executors.
    outputs.pop('portable', None)
    measured = abis if path else [abi for abi in abis if abi in targets.HOST]
    rows = behavior.compare_checks(pin, outputs, measured, checks, probe.LIBRARIES) if measured else []
    after, current, current_receipt = fingerprint()
    changed = {key for key in inputs.keys() | current.keys() if inputs.get(key) != current.get(key)}
    changed.update(name for name, value in artifacts.items() if behavior.digest(source.parent / name) != value)
    if before != after:
        changed.add('reference identity')
    if receipt != current_receipt:
        changed.add('Moto receipt')
    if changed:
        raise ValueError('LP32 inputs or artifacts changed during comparison: ' + ', '.join(sorted(changed)))
    rows = [row for row in rows if row['status'] != 'untested']
    if not path and targets.ARM in abis:
        if hosts:
            print(len(rows), 'i686 entries matched ZX, native and portable. ARM link verified only.')
        else:
            print('ZX, native and portable postconditions passed. No ARM execution or coverage recorded.')
        return
    if path:
        artifacts['moto_capture'] = receipt
    report = {k: v for k, v in pin.items() if k != 'symbols'}
    remaining = pin['total'] - len(rows)
    label = ' and '.join('physical ARMv7' if abi == targets.ARM else 'i686' for abi in abis)
    report.update(verified=len(rows), failed=0, untested=remaining, missing=remaining, abis=abis,
                  inputs=inputs, artifacts=artifacts, device=device,
                  scope=f'Static API 35 LP32 Bionic exports on {label} compared with ZX and native on Linux x86-64.')
    return report, rows, times


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--suite', choices=PROBES, default='time64')
    arm = parser.add_mutually_exclusive_group()
    arm.add_argument('--record-moto', type=Path)
    arm.add_argument('--use-moto', type=Path)
    parser.add_argument('--report', type=Path, help='Measure host timings and save paired coverage and benchmark files')
    args = parser.parse_args()
    probe = PROBES[args.suite]
    needs_arm = targets.ARM in reference_abis(probe)
    if not needs_arm and (args.record_moto or args.use_moto):
        parser.error('This export is absent on ARMv7')
    if needs_arm and args.report and not args.use_moto:
        parser.error('--report needs matching physical measurements via --use-moto')
    if platform.system() != 'Linux' or platform.machine() != 'x86_64':
        parser.error('Expected Linux x86-64 with IA32 execution')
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
        arm = None
        if needs_arm:
            reference(probe, tools, targets.ARM)
            arm = getattr(probe, 'build', targets.build)(tools, targets.ARM, source, set(probe.groups()))
        else:
            probe.check_inventory(pin)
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
        metric = 'Launch to exit including stdout, one warmup then nine rotating rounds'
        if needs_arm:
            metric += '. ARMv7 measured separately including USB ADB transport'
        benchmark = dict(report, cases=count, host=platform.platform(), metric=metric,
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
        _, _, count, image, native, *references = sys.argv
        commands = {}
        if references:
            x86, = references
            commands[targets.X86] = [x86]
        commands.update(zx=[behavior.RUNNER, image], native=[native])
        print(json.dumps(targets.launches(commands, int(count))))
    else:
        main()
