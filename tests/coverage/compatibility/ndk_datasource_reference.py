"""Check ARMv7 calls and observations for API 28 media source callbacks."""

from pathlib import Path
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_datasource as probe
import ndk_extractor_reference as extractor
import ndk_mediaformat_reference as media

LIBRARY = media.LIBRARY
SYSTEM_API_28 = media.SYSTEM_API_28
NDK_FILES = {
    **extractor.NDK_FILES,
    'include/media/NdkMediaDataSource.h': '8dfd8c7c64998fe0cc9542764ecdc9b4e588bbef494d5a96154dbdf4cc57b99e',
}
REFERENCE_INPUTS = {**NDK_FILES, LIBRARY: SYSTEM_API_28}
INPUTS = (media, extractor)
HELPERS = {'AMediaDataSource_delete', 'AMediaExtractor_new', 'AMediaExtractor_selectTrack',
           'AMediaExtractor_readSampleData', 'AMediaExtractor_advance', 'AMediaExtractor_getSampleTime',
           'AMediaExtractor_getTrackCount', 'AMediaExtractor_seekTo'}
toolchain = media.toolchain


def device_program():
    return media.checked_program(extractor.physical_probe(probe), HELPERS)


def build(tools, root, pin):
    return media.build_media(tools, root, pin, extractor.physical_probe(probe), NDK_FILES, HELPERS, set())


def validate(text):
    outputs = probe.parse(text)
    behavior.check_moto_results(probe, set(probe.groups()), outputs)
    return sum(map(len, outputs.values()))


if __name__ == '__main__':
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-datasource-') as scratch:
        build(toolchain(pin), Path(scratch), pin)
    print(len(probe.groups()), 'ARMv7 media callback exports linked only, no coverage recorded')
