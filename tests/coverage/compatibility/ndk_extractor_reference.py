"""Check ARMv7 linkage and observations for local WAV extraction."""

from pathlib import Path
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_extractor as probe
import ndk_mediaformat_reference as media

LIBRARY = media.LIBRARY
SYSTEM_API_28 = media.SYSTEM_API_28
NDK_FILES = {
    **media.NDK_FILES,
    'include/media/NdkMediaExtractor.h': '40d9890da7ef132ecf86291e0a66b40feb59d6f44a481260f9056add9ee5e4c7',
    'include/media/NdkMediaCrypto.h': '6e20a2b3c506a7373a28d9a89cf309b4131341da4caf80fe746cbaccdda9636d',
}
REFERENCE_INPUTS = {**NDK_FILES, LIBRARY: SYSTEM_API_28}
INPUTS = (media,)
HELPERS = {'AMediaExtractor_delete', 'AMediaFormat_delete', 'AMediaFormat_getString',
           'AMediaFormat_getInt32', 'AMediaFormat_getInt64'}
toolchain = media.toolchain


def device_program():
    return media.checked_program(probe, HELPERS)


def build(tools, root, pin):
    return media.build_media(tools, root, pin, probe, NDK_FILES, HELPERS, set())


def validate(text):
    outputs = probe.parse(text)
    behavior.check_moto_results(probe, set(probe.groups()), outputs)
    return sum(map(len, outputs.values()))


if __name__ == '__main__':
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-extractor-') as scratch:
        build(toolchain(pin), Path(scratch), pin)
    print(len(probe.groups()), 'ARMv7 media extractor exports linked only, no coverage recorded')
