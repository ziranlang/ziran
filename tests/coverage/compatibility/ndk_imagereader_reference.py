"""Verify the API 28 image queue against media and versioned window exports."""

import ndk_api28_reference as api28
import ndk_hardwarebuffer_reference as buffer
import ndk_imagereader as probe
import ndk_targets as targets

toolchain = api28.media.toolchain
LIBRARY = api28.media.LIBRARY
INPUTS = (api28, api28.media, buffer)
HEADERS = {
    **buffer.HEADERS,
    'include/android/native_window.h': '5eaa1db82007f65e293b74a15edc2929b8a731c9ba277034c37e001c7ab24b48',
    'include/media/NdkImage.h': 'db4b1fffecace1dca8343f433bef0021148f52b8bf4f474fc8a5402e73f1f7a3',
    'include/media/NdkImageReader.h': '47ecdb0006c3564ca3540dfd64ee663c379b5b84f2d0f346ac6d3a0d151859d4',
    'include/media/NdkMediaError.h': api28.media.NDK_FILES['include/media/NdkMediaError.h'],
}
STUBS = {
    targets.ARM: api28.media.NDK_FILES['lib/arm-linux-androideabi/28/libmediandk.so'],
    targets.ARM64: '057bfc92b2d68696797fd879dde3efc2384822b3a195ccb5510956ae7a7c0e36',
    targets.X86: '4846e1f67b809cb91ad7f75444ac64d492c6ff3c21db8395da6177a5b51ce259',
    targets.X64: 'd97018ae24af36986c86587f2984ab911fc4b5b4810e698af3af8b93ada10f8b',
}
BINDINGS = {**probe.LIBRARIES, 'AHardwareBuffer_describe': 'libnativewindow.so'}
PREFIXES = ('AImage', 'ANativeWindow_', 'AHardwareBuffer_')

LINK_STUBS = {'libmediandk.so': STUBS, 'libnativewindow.so': buffer.STUBS}
LIBRARIES = {LIBRARY: api28.media.SYSTEM_API_28, **buffer.LIBRARIES}
REFERENCE_INPUTS = api28.reference_inputs(HEADERS, LINK_STUBS, LIBRARIES)


def device_program(abi=targets.ARM):
    return api28.device_program(abi, probe.program(), BINDINGS)


def build(tools, root, pin, abi=targets.ARM):
    return api28.build(tools, root, pin, abi, probe, HEADERS, LINK_STUBS, PREFIXES, BINDINGS)


def validate(text):
    return api28.validate(probe, text)


if __name__ == '__main__':
    api28.main(probe, build, BINDINGS, LIBRARIES)
