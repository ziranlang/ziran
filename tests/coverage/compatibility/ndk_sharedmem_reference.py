"""Verify real ARMv7 calls to the Android shared memory exports."""

from pathlib import Path
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_qualifiers_reference as android
import ndk_sharedmem as probe

HEADER = '2314b7b0d81b77b23e99094911cbcc603e10e1860740c3546b0dfca683e3e9c4'
LIBRARY = android.LIBRARY
SYSTEM_API_28 = android.SYSTEM_API_28
REFERENCE_INPUTS = {'sharedmem.h': HEADER, 'API 28 link stub': android.LINK_API_28, LIBRARY: SYSTEM_API_28}
INPUTS = (android,)
toolchain = android.toolchain


def device_program():
    return android.device_program(probe)


def build(tools, root, pin):
    return android.build_android(tools, root, pin, probe, 'sharedmem.h', HEADER, 'ASharedMemory_', set())


def validate(text):
    outputs = probe.parse(text)
    behavior.check_moto_results(probe, set(probe.groups()), outputs)
    return sum(map(len, outputs.values()))


if __name__ == '__main__':
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-sharedmem-') as scratch:
        build(toolchain(pin), Path(scratch), pin)
    print(len(probe.groups()), 'ARMv7 shared memory exports linked only, no coverage recorded')
