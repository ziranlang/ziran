"""Compare semaphore controls across Bionic and guest runtimes without awarding coverage."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_children
import ndk_guest_checks
import ndk_io
import ndk_mapped_ipc
import ndk_semctl_cases
import ndk_semops
import ndk_targets as targets

SUITES = (ndk_semctl_cases,)
INPUTS = (*SUITES, ndk_io, ndk_mapped_ipc, ndk_semops)
MODULE_INPUTS = ndk_semops.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_mapped_ipc.program(SUITES, drop_privileges=True)


def parse(text):
    return ndk_io.parse(text, SUITES)


def verify():
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    checks = groups()['semctl']
    with tempfile.TemporaryDirectory(prefix='ndk-semctl-') as scratch:
        source = Path(scratch) / 'calls.c'
        source.write_text(program())
        for abi in (*targets.HOST, targets.ARM):
            behavior.reference_inputs(tools, None, abi)
            binary = targets.build(tools, abi, source, {'semctl'})
            if abi == targets.ARM:
                print(abi, 'linked only')
                continue
            values = parse(subprocess.check_output([binary], cwd=scratch, text=True, timeout=10))['semctl']
            failed = [label for label, ok in zip(checks, values, strict=True) if not ok]
            print(abi, sum(values), 'of', len(checks), 'passed')
            if failed:
                print('Failed checks:', ', '.join(failed))
                if abi == targets.X64:
                    raise ValueError('Unexpected x86-64 semaphore control results')


if __name__ == '__main__':
    ndk_children.observe(verify)
    if sys.argv[1:] != ['--observe']:
        ndk_guest_checks.verify(sys.modules[__name__])
        ndk_guest_checks.verify(ndk_semops)
