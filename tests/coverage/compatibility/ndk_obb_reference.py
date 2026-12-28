"""Verify Android expansion-file calls in a dynamically linked ARMv7 program."""

from pathlib import Path
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_obb as probe
import ndk_qualifiers_reference as android

HEADER = 'fd3e7a17778fa696a0fce301b5d50ed840d555b804f6d1b5b8f03d7fbb39283b'
LIBRARY = android.LIBRARY
SYSTEM_API_28 = android.SYSTEM_API_28
REFERENCE_INPUTS = {'obb.h': HEADER, 'API 28 link stub': android.LINK_API_28, LIBRARY: SYSTEM_API_28}
INPUTS = (android,)
toolchain = android.toolchain


def device_program():
    return android.device_program(probe)


def build(tools, root, pin):
    return android.build_android(tools, root, pin, probe, 'obb.h', HEADER, 'AObb', {'AObbInfo_delete'})


def validate(text):
    outputs = probe.parse(text)
    behavior.check_moto_results(probe, set(probe.groups()), outputs)
    return sum(map(len, outputs.values()))


if __name__ == '__main__':
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-obb-') as scratch:
        build(toolchain(pin), Path(scratch), pin)
    print(len(probe.groups()), 'ARMv7 OBB exports linked only, no coverage recorded')
