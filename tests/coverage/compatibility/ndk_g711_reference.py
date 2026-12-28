"""Check API 28 G.711 decoder calls and the ARMv7 library binding."""

from pathlib import Path
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_g711 as probe
import ndk_mediaformat_reference as media

LIBRARY = media.LIBRARY
SYSTEM_API_28 = media.SYSTEM_API_28
NDK_FILES = {
    **media.NDK_FILES,
    'include/android/api-level.h': 'bc37140b1a3a18903f8ef2cb4e15df3e941bf80f22d75c10e14f4f2eefa45622',
    'include/media/NdkMediaCodec.h': '0a5d403b44dd13c915b3246ecc683376690b6c8ebc6c268e3a2472edb884fbc2',
    'include/media/NdkMediaCrypto.h': '6e20a2b3c506a7373a28d9a89cf309b4131341da4caf80fe746cbaccdda9636d',
}
REFERENCE_INPUTS = {**NDK_FILES, LIBRARY: SYSTEM_API_28}
INPUTS = (media,)
HELPERS = {'AMediaCodec_delete', 'AMediaCodec_releaseName', 'AMediaFormat_new', 'AMediaFormat_delete',
           'AMediaFormat_getString', 'AMediaFormat_getInt32', 'AMediaFormat_setString', 'AMediaFormat_setInt32'}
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
    with tempfile.TemporaryDirectory(prefix='ndk-g711-') as scratch:
        build(toolchain(pin), Path(scratch), pin)
    print(len(probe.groups()), 'ARMv7 codec exports linked only, no coverage recorded')
