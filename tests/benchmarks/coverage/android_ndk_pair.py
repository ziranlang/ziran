"""Pair a completed static NDK host benchmark with a later physical Moto run."""

import argparse
import json
import os
from pathlib import Path
from statistics import median
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests/coverage/compatibility'))
sys.path.insert(0, str(ROOT / 'website/scripts'))
from native import inventory
import ndk_behavior as behavior
import ndk_targets as targets
import site_ndk


def read_host(probe, base, evidence, timing):
    if evidence['abis'] != list(targets.HOST) or evidence['failed']:
        raise ValueError('Expected a passing x86 and x86-64 host benchmark only')
    site_ndk.merge_capture(base, evidence, probe)
    site_ndk.check_benchmark(evidence, timing)
    # Require identical probe and observer code even if a changed harness
    # happens to generate exactly the same C source.
    inputs = evidence['inputs']
    files = [*behavior.probe_inputs(probe), Path(behavior.__file__), Path(targets.__file__),
             behavior.HERE / 'android-ndk.json', behavior.HERE / 'native.py',
             Path(__file__).with_name('android_ndk.py')]
    for path in files:
        if inputs[path.name] != behavior.digest(path):
            raise ValueError(f'Host measurement used a different {path.name}')
    checks = probe.groups()
    exports = {abi: targets.exported_names(abi, checks) for abi in targets.HOST}
    outputs = {key: {} for key in (*targets.HOST, 'zx', 'native')}
    for row in evidence['results']:
        abi, symbol = row['id'].split('/', 1)
        name = exports[abi][symbol.split(':')[1].split('@@')[0]]
        outputs[abi][name] = row['reference']
        # merge_capture already checked that both rows use the same values.
        for backend, result in row['executors'].items():
            outputs[backend][name] = result['values']
    return outputs


def pair(name, evidence, timing, receipt):
    if name not in behavior.PROBES or name == 'traps':
        raise ValueError('Expected a static NDK extension with an ARM reference')
    probe = behavior.extra_program(**{name: True})
    base = json.loads(site_ndk.REPORT.read_text())['results']
    outputs = read_host(probe, base, evidence, timing)
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    arm = targets.ARM
    checks = probe.groups()
    archives = behavior.reference_inputs(tools, probe, arm)
    with tempfile.TemporaryDirectory(prefix='ndk-pair-') as scratch:
        source = Path(scratch) / 'calls.c'
        source.write_text(probe.program())
        binary = getattr(probe, 'build', targets.build)(tools, arm, source, set(checks))
        identity = behavior.moto_identity(pin, source, binary, probe)
        if identity['source'] != evidence['artifacts']['calls.c']:
            raise ValueError('ARM and host sources differ')
        digest = behavior.digest(receipt)
        raw, samples, device = behavior.read_moto(receipt, identity, 9)
        if device['api'] != 28 or behavior.digest(receipt) != digest:
            raise ValueError('Unexpected Moto API level or changed receipt')
    outputs[arm] = probe.parse(raw[arm])
    behavior.check_moto_results(probe, set(checks), outputs[arm])
    abis = [*targets.HOST, arm]
    rows = [r for r in behavior.compare_checks(pin, outputs, abis, checks, probe.LIBRARIES)
            if r['status'] != 'untested']
    if ([r for r in rows if r['id'].split('/')[0] in targets.HOST] != evidence['results'] or
            len(rows) != len(checks) * len(abis) or any(r['status'] != 'pass' for r in rows)):
        raise ValueError('Host evidence changed or ARM checks do not match the measured executors')
    remaining = pin['total'] - len(rows)
    meta = {k: v for k, v in evidence.items() if k != 'results'}
    meta.update(abis=abis, device=device, verified=len(rows), untested=remaining, missing=remaining,
                inputs={**meta['inputs'], arm: archives, Path(__file__).name: behavior.digest(Path(__file__))},
                artifacts={**meta['artifacts'], arm: identity['binary'], 'moto_capture': digest})
    paired = dict(meta, results=rows)
    times = {**timing['benchmark']['samples_ns'], **samples}
    benchmark = dict(meta, cases=sum(len(r['arguments']) for r in rows), host=timing['host'],
                     metric=timing['metric'] + '. ARMv7 measured separately including USB ADB transport',
                     benchmark=dict(samples_ns=times, median_ns={k: median(v) for k, v in times.items()}))
    site_ndk.merge_capture(base, paired, probe)
    site_ndk.check_benchmark(paired, benchmark)
    return paired, benchmark


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', choices=sorted(behavior.PROBES.keys() - {'traps'}))
    parser.add_argument('--host-report', type=Path, required=True)
    parser.add_argument('--host-benchmark', type=Path, required=True)
    parser.add_argument('--use-moto', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True, help='New directory for both verified files')
    args = parser.parse_args()
    report, benchmark = pair(args.probe, json.loads(args.host_report.read_text()),
                             json.loads(args.host_benchmark.read_text()), args.use_moto)
    args.output.mkdir()
    with (args.output / 'report.json').open('x') as stream:
        json.dump(report, stream, separators=(',', ':'))
        stream.write('\n')
    with (args.output / 'benchmark.json').open('x') as stream:
        json.dump(benchmark, stream, indent=2)
        stream.write('\n')
    print(report['verified'], 'verified entries,', benchmark['cases'], 'cases')


if __name__ == '__main__':
    main()
