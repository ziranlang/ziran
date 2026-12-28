"""Link the Android looper program and verify direct calls before device use."""

import os
from pathlib import Path
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_looper as probe
import ndk_qualifiers_reference as android

HEADER = 'fe73561876beb407d7fe8aa06ef64cc2ea99aa46badfac234fb01559c7661e53'
LIBRARY = android.LIBRARY
SYSTEM_API_28 = android.SYSTEM_API_28
REFERENCE_INPUTS = {'looper.h': HEADER, 'API 28 link stub': android.LINK_API_28, LIBRARY: SYSTEM_API_28}
INPUTS = (android,)


def device_program():
    return android.device_program(probe)


def build(tools, root, pin):
    return android.build_android(tools, root, pin, probe, 'looper.h', HEADER, 'ALooper_', set())


def validate(text):
    outputs = probe.parse(text)
    behavior.check_moto_results(probe, set(probe.groups()), outputs)
    return sum(map(len, outputs.values()))


def toolchain(pin):
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    return sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'


if __name__ == '__main__':
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-looper-') as scratch:
        build(toolchain(pin), Path(scratch), pin)
    print(len(probe.groups()), 'ARMv7 looper exports linked only, no coverage recorded')
