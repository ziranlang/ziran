"""Android looper behavior on the calling thread using nonblocking pipes."""

import ndk_io
import ndk_looper_cases
import ndk_readiness

SUITES = (ndk_looper_cases,)
INPUTS = (*SUITES, ndk_io, ndk_readiness)
MODULE_INPUTS = ndk_readiness.MODULE_INPUTS
LIBRARIES = dict.fromkeys(ndk_io.groups(SUITES), 'libandroid.so')


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
