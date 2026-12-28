"""Capture pinned static AArch64 programs on an exclusively reserved Android device."""

import argparse
import json
import math
import os
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile
from uuid import uuid4

DRIVER = Path(__file__).resolve()
COMPAT = DRIVER.parents[2] / 'coverage/compatibility'
sys.path.insert(0, str(COMPAT))
from native import inventory
import ndk_arm64_reference as reference
import ndk_behavior as behavior
import ndk_targets as targets

ABI = targets.ARM64
SAMPLES = 9
# Private IPC namespaces, explicit x86 traps and special child observers have
# separate launch requirements. Never launch a link-only suite implicitly.
PROGRAMS = ('base', *(key for key in behavior.PROBES if key not in {
    'segments', 'msgctl', 'shmctl', 'semctl', 'traps', 'assertions', 'cxxabi'}))


def inputs(pin, tools, probe, binary):
    files = [DRIVER, Path(reference.__file__), Path(behavior.__file__), Path(targets.__file__),
             COMPAT / 'native.py', COMPAT / 'android-ndk.json', COMPAT / 'ndk_conversions.py',
             COMPAT / 'ndk_process.py', COMPAT / 'ndk_stdio.py', *behavior.probe_inputs(probe)]
    return dict(pin=pin['sha256'], abi=ABI, source=behavior.digest(binary.parent / 'calls.c'),
                binary=behavior.digest(binary), archives=behavior.reference_inputs(tools, probe, ABI),
                files={path.name: behavior.digest(path) for path in files})


def check_device(device):
    if (not isinstance(device, dict) or device.get('abi') != 'arm64-v8a' or
            device.get('machine') != 'aarch64' or type(device.get('api')) is not int or
            device['api'] < 21 or not isinstance(device.get('model'), str) or not device['model'].strip() or
            device.get('transport') not in ('usb', 'wireless')):
        raise ValueError('Expected a physical Android ARM64 reference')


def validate(payload, identity, probe):
    if payload['identity'] != identity or identity['abi'] != ABI:
        raise ValueError('Changed ARM64 benchmark inputs')
    check_device(payload['device'])
    samples = payload['samples_ns']
    if not isinstance(samples, list) or len(samples) != SAMPLES or any(type(n) is not int or n <= 0 for n in samples):
        raise ValueError('Incomplete ARM64 launch timings')
    rows = (probe or behavior).parse(payload['output'])
    behavior.check_moto_results(probe, set(reference.declarations(probe)), rows)
    if probe is None and any(not math.isfinite(x) for row in rows.values() for x in row):
        raise ValueError('Non-finite ARM64 reference result')
    return rows


def measure(binary, physical_serial):
    # The caller holds the device reservation throughout. Never select a
    # different ADB endpoint on disconnect or acquire a second lock here.
    endpoint = os.environ.get('ANDROID_SERIAL')
    if not endpoint or not physical_serial:
        raise ValueError('Use a reserved ANDROID_SERIAL and the expected physical serial')
    adb = ['adb', '-s', endpoint]

    def shell(*args):
        return subprocess.check_output([*adb, 'shell', *args], text=True, timeout=20).strip()

    def inspect():
        if shell('getprop', 'ro.serialno') != physical_serial or shell('getprop', 'ro.kernel.qemu') == '1':
            raise ValueError('Unexpected physical device')
        device = dict(abi=shell('getprop', 'ro.product.cpu.abi'), machine=shell('uname', '-m'),
                      api=int(shell('getprop', 'ro.build.version.sdk')), model=shell('getprop', 'ro.product.model'),
                      transport='wireless' if ':' in endpoint else 'usb')
        check_device(device)
        return device

    device = inspect()
    work = '/data/local/tmp/ziran-ndk64-' + uuid4().hex
    remote = work + '/probe'
    shell('mkdir', '-m', '700', work)
    try:
        subprocess.run([*adb, 'push', binary, remote], check=True, stdout=subprocess.DEVNULL, timeout=45)
        shell('chmod', '700', remote)
        expected = [behavior.digest(binary), remote]
        if shell('sha256sum', remote).split() != expected:
            raise ValueError('ARM64 executable changed in transit')
        command = f'cd {work} && unset ZIRAN_NDK_ABSENT && TZ=UTC0 ZIRAN_NDK_TEST=api35 ./probe'
        output, samples = targets.launches({ABI: [*adb, 'shell', command]}, SAMPLES)
        if shell('ls', '-A', work) != 'probe' or shell('sha256sum', remote).split() != expected:
            raise ValueError('Unexpected files or modified ARM64 executable')
        if inspect() != device:
            raise ValueError('Device changed during ARM64 capture')
    finally:
        if shell('getprop', 'ro.serialno') != physical_serial:
            raise ValueError('Device changed before ARM64 cleanup')
        shell('rm', '-rf', work)
        shell('test', '!', '-e', work)
    return dict(output=output[ABI], samples_ns=samples[ABI], device=device)


def run(suite, pin, tools, entries, root, destination, physical_serial):
    if physical_serial is not None and destination.exists():
        raise FileExistsError(destination)
    required, probe, binary = reference.build(tools, entries, suite, root)
    identity = inputs(pin, tools, probe, binary)
    if physical_serial is None:
        payload = json.loads(destination.read_text())
    else:
        payload = dict(identity=identity, **measure(binary, physical_serial))
    rows = validate(payload, identity, probe)
    if len(required) != len(rows) or inputs(pin, tools, probe, binary) != identity:
        raise ValueError('Inconsistent ARM64 program or inputs')
    if physical_serial is not None:
        with destination.open('x') as stream:
            json.dump(payload, stream)
            stream.write('\n')
    print(suite, payload['device']['model'], len(rows), 'exports, median ns including ADB',
          median(payload['samples_ns']), 'reference only, no coverage awarded', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suites', nargs='+', choices=PROGRAMS)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--record', type=Path, help='Directory for new physical receipts')
    mode.add_argument('--verify', type=Path, help='Check saved receipts offline against rebuilt programs')
    parser.add_argument('--physical-serial', help='Expected physical device serial for recording only')
    args = parser.parse_args()
    if len(set(args.suites)) != len(args.suites):
        parser.error('Duplicate programs')
    if (args.record is not None) != bool(args.physical_serial) or args.physical_serial == '':
        parser.error('--record requires --physical-serial and --verify must be offline')
    directory = args.record or args.verify
    if args.record:
        directory.mkdir(exist_ok=True)
        if any((directory / (name + '.json')).exists() for name in args.suites):
            parser.error('Existing physical receipt. Select only new programs.')
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    entries = {key.split('@@')[0] for key in pin['symbols'] if key.startswith(ABI + '/')}
    for suite in args.suites:
        with tempfile.TemporaryDirectory(prefix='ndk64-' + suite + '-') as scratch:
            run(suite, pin, tools, entries, Path(scratch), directory / (suite + '.json'), args.physical_serial)


if __name__ == '__main__':
    main()
