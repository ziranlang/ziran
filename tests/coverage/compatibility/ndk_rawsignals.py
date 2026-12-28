"""LP32 Linux signal entry points exported by Bionic."""

import ndk_io
import ndk_rawsignal_cases
import ndk_readiness

SUITES = (ndk_rawsignal_cases,)
INPUTS = (*SUITES, ndk_io, ndk_readiness)
MODULE_INPUTS = ndk_readiness.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
