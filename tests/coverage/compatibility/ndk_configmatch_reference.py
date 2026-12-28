"""Link resource selection against the physical API 28 configuration interface."""

from pathlib import Path
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_configmatch as probe
import ndk_configmatch_cases as cases
import ndk_qualifiers_reference as android

LIBRARY = android.LIBRARY
SYSTEM_API_28 = android.SYSTEM_API_28
REFERENCE_INPUTS = android.REFERENCE_INPUTS
INPUTS = (android,)
toolchain = android.toolchain


def device_program():
    return android.device_program(probe)


def build(tools, root, pin):
    helpers = {'AConfiguration_new', 'AConfiguration_delete'}
    helpers.update('AConfiguration_set' + field for field in cases.FIELDS)
    return android.build_android(tools, root, pin, probe, 'configuration.h', android.HEADER,
                                 'AConfiguration_', helpers)


def validate(text):
    outputs = probe.parse(text)
    behavior.check_moto_results(probe, set(probe.groups()), outputs)
    return sum(map(len, outputs.values()))


if __name__ == '__main__':
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-configmatch-') as scratch:
        build(toolchain(pin), Path(scratch), pin)
    print(len(probe.groups()), 'resource selection exports linked only, no coverage recorded')
