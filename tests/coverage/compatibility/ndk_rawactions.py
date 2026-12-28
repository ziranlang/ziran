"""LP32 Bionic signal actions with the legacy and full kernel masks."""

import ndk_io
import ndk_rawactions_cases
import ndk_readiness

SUITES = (ndk_rawactions_cases,)
INPUTS = (*SUITES, ndk_io, ndk_readiness)
MODULE_INPUTS = ndk_readiness.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
