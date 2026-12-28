"""Compare Android's synchronous G.711 codecs using the full 8-bit input domain."""

import ndk_g711_cases
import ndk_io
import ndk_readiness

SUITES = (ndk_g711_cases,)
INPUTS = (*SUITES, ndk_io, ndk_readiness)
MODULE_INPUTS = ndk_readiness.MODULE_INPUTS
LIBRARIES = dict.fromkeys(ndk_io.groups(SUITES), 'libmediandk.so')


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
