"""Match a physical ARM64 receipt against a fresh two-ABI host comparison."""

import argparse
import json
import os
from pathlib import Path
import platform
from statistics import median
import sys
import tempfile

import android_arm64 as arm
from android_arm64 import ABI, behavior, targets

DRIVER = Path(__file__).resolve()
sys.path.insert(0, str(behavior.ROOT / 'website/scripts'))
import site_ndk


def guest_outputs(host, probe):
    # The site validator reconstructs every row, including signed zeros, and
    # requires identical executor data on both x86 reference architectures.
    if host['abis'] != list(targets.HOST) or host['failed']:
        raise ValueError('Expected a complete passing host run on both x86 ABIs')
    site_ndk.validate(host, probe=probe)
    names = targets.exported_names(targets.X64, arm.reference.declarations(probe))
    outputs = {'zx': {}, 'native': {}}
    for row in host['results']:
        if row['status'] == 'untested' or not row['id'].startswith(targets.X64 + '/'):
            continue
        key = names[row['id'].split(':')[1].split('@@')[0]]
        for backend in outputs:
            outputs[backend][key] = row['executors'][backend]['values']
    return outputs


def compare(pin, probe, host, physical):
    outputs = guest_outputs(host, probe)
    outputs[ABI] = physical
    if probe is None:
        rows = behavior.compare_targets(pin, outputs, [ABI])
    else:
        rows = behavior.compare_checks(pin, outputs, [ABI], probe.groups(), probe.LIBRARIES)
    measured = [row for row in rows if row['status'] != 'untested']
    failures = [r['id'] for r in measured if r['status'] != 'pass']
    if failures or len(measured) != len(physical):
        raise ValueError(f'Incomplete or mismatched ARM64 results: {failures}')
    return measured


def pair(suite, receipt, timed):
    if suite not in arm.PROGRAMS:
        raise ValueError('Expected a static ARM64 program')
    pin = arm.inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    entries = {key.split('@@')[0] for key in pin['symbols'] if key.startswith(ABI + '/')}
    digest = behavior.digest(receipt)
    driver = behavior.digest(DRIVER)
    payload = json.loads(receipt.read_text())
    with tempfile.TemporaryDirectory(prefix='ndk64-pair-') as scratch:
        _, probe, binary = arm.reference.build(tools, entries, suite, Path(scratch))
        identity = arm.inputs(pin, tools, probe, binary)
        physical = arm.validate(payload, identity, probe)
        options = {} if suite == 'base' else {suite: True}
        host = behavior.measure(pin, samples=arm.SAMPLES if timed else 0, **options)
        if (behavior.digest(receipt) != digest or behavior.digest(DRIVER) != driver or
                arm.inputs(pin, tools, probe, binary) != identity or
                host['artifacts']['calls.c'] != identity['source']):
            raise ValueError('Changed ARM64 inputs, receipt or guest source')
    for name, fingerprint in identity['files'].items():
        if name not in (arm.DRIVER.name, Path(arm.reference.__file__).name) and host['inputs'].get(name) != fingerprint:
            raise ValueError(f'Host and ARM64 observers differ for {name}')
    measured = compare(pin, probe, host, physical)
    if not timed:
        print(len(measured), 'ARM64 exports matched, no timings saved')
        return None
    # The x86 programs served as independent controls. Existing measurements
    # are not overwritten or counted a second time in this ARM64 capture.
    inputs = {k: v for k, v in host['inputs'].items() if k not in targets.HOST}
    inputs.update(identity['files'])
    inputs.update({DRIVER.name: driver, ABI: identity['archives']})
    artifacts = {k: host['artifacts'][k] for k in ('calls.c', 'calls.zx', 'calls')}
    artifacts.update({ABI: identity['binary'], 'arm64_capture': digest})
    report = {k: v for k, v in pin.items() if k != 'symbols'}
    remaining = pin['total'] - len(measured)
    report.update(verified=len(measured), missing=remaining, untested=remaining, failed=0,
                  abis=[ABI], device=payload['device'], inputs=inputs, artifacts=artifacts,
                  scope='Static API 35 NDK on physical ARM64 compared with ZX and native on Linux x86-64.')
    times = {key: host['benchmark']['samples_ns'][key] for key in ('zx', 'native')}
    times[ABI] = payload['samples_ns']
    if any(len(series) != arm.SAMPLES or any(type(n) is not int or n <= 0 for n in series)
           for series in times.values()):
        raise ValueError('Incomplete executor samples')
    transport = payload['device']['transport']
    benchmark = dict(report, cases=sum(len(r['arguments']) for r in measured), host=platform.platform(),
                     metric='Launch to exit including stdout, one warmup then nine rotating rounds. '
                            f'ARM64 measured separately including {transport} ADB transport',
                     benchmark=dict(samples_ns=times, median_ns={k: median(v) for k, v in times.items()}))
    return dict(report, results=measured), benchmark


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', choices=arm.PROGRAMS)
    parser.add_argument('receipt', type=Path)
    parser.add_argument('--output', type=Path, help='Time host executors and create a new evidence directory')
    args = parser.parse_args()
    if args.output and args.output.exists():
        parser.error('Choose a new directory to preserve prior evidence')
    result = pair(args.suite, args.receipt, args.output is not None)
    if result:
        evidence, benchmark = result
        args.output.mkdir()
        for name, data in [('report', evidence), ('benchmark', benchmark)]:
            with (args.output / (name + '.json')).open('x') as stream:
                json.dump(data, stream, separators=(',', ':'), allow_nan=False)
                stream.write('\n')
        print(evidence['verified'], 'ARM64 exports,', benchmark['cases'], 'cases, median ns',
              benchmark['benchmark']['median_ns'])


if __name__ == '__main__':
    main()
