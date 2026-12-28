"""LP32 Bionic readiness entry points."""

import ndk_io
import ndk_rawwait_cases
import ndk_readiness
import ndk_wait_cases

SUITES = (ndk_rawwait_cases,)
INPUTS = (*SUITES, ndk_io, ndk_readiness, ndk_wait_cases)
MODULE_INPUTS = ndk_readiness.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
