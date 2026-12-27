"""Host-backed entropy, bounded random draws and resolver identifiers."""

import ndk_entropy_cases
import ndk_io

SUITES = (ndk_entropy_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('zx-runtime/src/zx/value.c', 'zx-runner/src/platform/posix/host.c')
LIBRARIES = {}
KERNEL_REQUESTS = frozenset({'getrandom'})


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
