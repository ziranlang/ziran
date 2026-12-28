"""Cross-link Android 9 NNAPI calls without running or counting the reference."""

from pathlib import Path
import tempfile

from native import inventory
import ndk_api28_reference as api28
import ndk_nnapi as probe
import ndk_sharedmem_reference as sharedmem
import ndk_targets as targets
from ndk_mediaformat_reference import toolchain

LIBRARY = '/system/lib/libneuralnetworks.so'
INPUTS = (api28, sharedmem, sharedmem.android)
BRANCHES = api28.BRANCHES
HEADERS = {
    'include/android/sharedmem.h': sharedmem.HEADER,
    'include/android/NeuralNetworks.h': '400baceb073cc478ed484581dc58c61120e9e362f1185d93e06e5512c529598e',
    'include/android/NeuralNetworksTypes.h': '602b6ea1ce89b5b935f1c7047fda32da645f60dc29aa030ad38b166175740da2',
}
STUBS = {
    targets.ARM: '2f0ed7d05aa55a8fcaf089ec5cc8ec08e313d43c0f233dcf6b7230d02a0209e1',
    targets.ARM64: 'e20e38729ed6444768e8ec651939f9a60024eb054e33c24c213330e924043ee8',
    targets.X86: '2905132d0ce67d22f2f70bd9fd64ac96db482bee9f81de4b404c62401a58c225',
    targets.X64: 'c0b9a4bbe67158328aa5c0496c84ab9ac9d89b723176d92ca00b3fae65daae2e',
}
ANDROID_STUBS = {
    targets.ARM: sharedmem.android.LINK_API_28,
    targets.ARM64: '83cdadcd4eba2908cd894a789af0e983528298079dd1bb0f99c02d8580824816',
    targets.X86: '9e2bdf596ddee83fab2a2fb98a5d26d6b960e3b28209198c048c976427eaf856',
    targets.X64: '081822836de9858ad00131f7ba0896e90007eacc7cef8b3f3374ed6b49848c94',
}
HELPERS = {f'ANeuralNetworks{kind}_free' for kind in ('Model', 'Compilation', 'Execution', 'Event', 'Memory')}
BINDINGS = {**probe.LIBRARIES, **dict.fromkeys(HELPERS, 'libneuralnetworks.so'),
            'ASharedMemory_create': 'libandroid.so'}
PREFIXES = ('ANeuralNetworks', 'ASharedMemory_')


def device_program(abi=targets.ARM):
    return api28.device_program(abi, probe.program(), BINDINGS)


def check_symbols(abi, relocations, imports):
    api28.check_symbols(abi, relocations, imports, PREFIXES, BINDINGS)


def build(tools, root, pin, abi=targets.ARM):
    stubs = {'libneuralnetworks.so': STUBS, 'libandroid.so': ANDROID_STUBS}
    return api28.build(tools, root, pin, abi, probe, HEADERS, stubs, PREFIXES, BINDINGS)


def validate(text):
    return api28.validate(probe, text)


if __name__ == '__main__':
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-nnapi-') as scratch:
        for abi in STUBS:
            build(toolchain(pin), Path(scratch), pin, abi)
            print(abi, len(probe.groups()), 'NNAPI exports linked only, no coverage recorded')
