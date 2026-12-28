"""Measure the shared OpenSL ES and OpenMAX AL engine on Android and Linux."""

import argparse
import json
from pathlib import Path
import platform
from statistics import median
import tempfile

import android_system as system
from native import inventory
import ndk_behavior as behavior
import ndk_engine_reference as reference
import ndk_targets as targets


DRIVER = Path(__file__).resolve()
ARM = targets.ARM


def record(path, pin, exe):
    if path.exists():
        raise FileExistsError(path)
    driver = behavior.digest(DRIVER)
    identity = system.inputs(reference, pin, exe)
    reference.check_libraries()
    raw, times, device = targets.moto_runs(exe, system.SAMPLES)
    reference.check_libraries()
    if (device['api'] != 28 or system.inputs(reference, pin, exe) != identity
            or behavior.digest(DRIVER) != driver):
        raise ValueError('Engine inputs or API level changed')
    count = reference.validate(raw[ARM])
    with path.open('x') as stream:
        json.dump(dict(identity=identity, driver=driver, device=device, output=raw[ARM], samples_ns=times[ARM]), stream)
    print(count, 'Moto checks, median ns including USB', median(times[ARM]), 'receipt', behavior.digest(path))


def compare(path, pin, exe, samples):
    driver = behavior.digest(DRIVER)
    receipt = behavior.digest(path)
    if json.loads(path.read_text())['driver'] != driver:
        raise ValueError('Engine benchmark driver changed')
    report, rows, times = system.compare(reference, pin, exe, path, samples)
    if receipt != report['artifacts']['moto_capture'] or behavior.digest(DRIVER) != driver:
        raise ValueError('Engine benchmark receipt or driver changed')
    report['inputs'][DRIVER.name] = driver
    report['scope'] = ('OpenSL ES and OpenMAX AL interface discovery on physical ARMv7 API 28 '
                       'compared with ZX and native on Linux x86-64.')
    return report, rows, times


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('--record-moto', type=Path)
    source.add_argument('--use-moto', type=Path)
    parser.add_argument('--report', type=Path, help='Measure the host and save paired results')
    args = parser.parse_args()
    if args.record_moto and args.report:
        parser.error('Host timings are required to report coverage')
    if platform.system() != 'Linux' or platform.machine() != 'x86_64':
        parser.error('Expected Linux x86-64')
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-engine-') as directory:
        exe = reference.build(reference.toolchain(pin), Path(directory), pin)
        if args.record_moto:
            record(args.record_moto, pin, exe)
            return
        output = DRIVER.with_name('android-ndk-engine.json')
        if args.report:
            if args.report.exists() or output.exists():
                raise FileExistsError('Existing engine measurements')
            behavior.command('make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run')
        report, rows, times = compare(args.use_moto, pin, exe, system.SAMPLES if args.report else 0)
        count = sum(len(row['arguments']) for row in rows)
        if not args.report:
            print(count, 'checks passed, no host timings or coverage saved')
            return
        medians = {key: median(values) for key, values in times.items()}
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
    main()
