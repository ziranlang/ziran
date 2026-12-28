"""Check the pinned Bionic shared memory exports without awarding coverage."""

import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_children
import ndk_io
import ndk_machine
import ndk_mapped_ipc
import ndk_shm_cases
import ndk_targets as targets

SUITES = (ndk_shm_cases,)
INPUTS = (*SUITES, ndk_io, ndk_mapped_ipc, ndk_machine)
MODULE_INPUTS = ndk_machine.MODULE_INPUTS
LIBRARIES = {}


class Partition:
    declarations = staticmethod(ndk_shm_cases.declarations)

    def __init__(self, control):
        self.control = control

    def checks(self):
        for case in ndk_shm_cases.checks():
            if (case[0] == 'shmctl') == self.control:
                yield case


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
    cases = groups()
    unexpected = []
    with tempfile.TemporaryDirectory(prefix='ndk-shm-') as scratch:
        source = Path(scratch) / 'calls.c'
        source.write_text(program())
        for abi in (*targets.HOST, targets.ARM):
            behavior.reference_inputs(tools, None, abi)
            binary = targets.build(tools, abi, source, set(cases))
            if abi == targets.ARM:
                print(abi, 'linked only')
                continue
            results = parse(subprocess.check_output([binary], cwd=scratch, text=True, timeout=10))
            for name, values in results.items():
                failed = [label for label, ok in zip(cases[name], values, strict=True) if not ok]
                print(abi, name, sum(values), 'of', len(values), 'passed')
                if failed:
                    print('Failed checks:', ', '.join(failed))
                    # The host rejects IPC_64 in the i686 control wrapper. Keep
                    # the failures visible without accepting a lifecycle regression.
                    if abi != targets.X86 or name != 'shmctl' or 'invalid command preserves contents' in failed:
                        unexpected.append((abi, name, failed))
    if unexpected:
        raise ValueError(f'Unexpected shared memory results: {unexpected}')


if __name__ == '__main__':
    ndk_children.observe(verify)
