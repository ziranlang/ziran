"""Check ARMv7 linkage and observations for local WAV extraction."""

from pathlib import Path
import tempfile
from types import SimpleNamespace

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


def split_sessions(source, marker):
    # The API 28 extractor service stalled on repeated binds in one client.
    # Fork before the first media call. Flush the first half before the parent
    # continues, even when the boundary falls in the middle of an output row.
    if source.count(marker) != 1:
        raise ValueError('Missing or ambiguous extractor session boundary')
    start = """#include <sys/wait.h>
#include <unistd.h>
int main(void) {
    pid_t child = fork();
    if (child < 0) return 90;
    if (!child) {
        alarm(12);
"""
    resume = """
        _exit(fflush(stdout) == 0 ? 0 : 91);
    }
    int status;
    if (waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status)) return 92;
    alarm(12);
"""
    return source.replace('int main(void) {', start).replace(marker, resume + marker)


def physical_probe(suite):
    def program():
        cases = [body for group in suite.groups().values() for body in group.values()]
        return split_sessions(suite.program(), '  { int ok = 0; ' + cases[len(cases) // 2])
    return SimpleNamespace(__name__=suite.__name__, groups=suite.groups, program=program)


def device_program():
    return media.checked_program(physical_probe(probe), HELPERS)


def build(tools, root, pin):
    return media.build_media(tools, root, pin, physical_probe(probe), NDK_FILES, HELPERS, set())


def validate(text):
    outputs = probe.parse(text)
    behavior.check_moto_results(probe, set(probe.groups()), outputs)
    return sum(map(len, outputs.values()))


if __name__ == '__main__':
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-extractor-') as scratch:
        build(toolchain(pin), Path(scratch), pin)
    print(len(probe.groups()), 'ARMv7 media extractor exports linked only, no coverage recorded')
