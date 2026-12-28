"""Cross-link single-layer CPU buffers against libnativewindow on Android 9."""

from pathlib import Path
import tempfile

from native import inventory
import ndk_api28_reference as api28
import ndk_hardwarebuffer as probe
import ndk_targets as targets
from ndk_mediaformat_reference import toolchain

LIBRARY = '/system/lib/libnativewindow.so'
INPUTS = (api28,)
HEADERS = {
    'include/android/hardware_buffer.h': '65ca83bdaea6c505f0636851c41b141b113066a04a2affea18d2303252480de8',
    'include/android/rect.h': '38c24c9f3e08b8e5a577e32d0a17fa55c3a50b5820128b2663972704b4c07706',
    'include/android/data_space.h': '75e7d509baf6b12e609b70757f451939db2b66cb3281069eafeb19ffe406177b',
}
STUBS = {
    targets.ARM: '8a9e434936477fb4c72c2181ede6cf922a8d45c03d3b4f4bc20a79020449deb5',
    targets.ARM64: '334b6dd52735b46a7314ed14ee3871330196430b5cca11c0b71a1e2f08d31f81',
    targets.X86: '67e21619a94db1980eeecb12ecf7f3e0569a7c9d23668d9f8a9bf39c51c6b726',
    targets.X64: 'd56a3ab3362bf77fb5f2f7613c13f27bea269a8fc9d485722d7682aa663bd877',
}
BINDINGS = {**probe.LIBRARIES, 'AHardwareBuffer_release': 'libnativewindow.so'}


def build(tools, root, pin, abi=targets.ARM):
    return api28.build(tools, root, pin, abi, probe, HEADERS, {'libnativewindow.so': STUBS},
                       ('AHardwareBuffer_',), BINDINGS)


def validate(text):
    return api28.validate(probe, text)


if __name__ == '__main__':
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-hardwarebuffer-') as scratch:
        for abi in STUBS:
            build(toolchain(pin), Path(scratch), pin, abi)
            print(abi, len(probe.groups()), 'buffer exports linked only, no coverage recorded')
