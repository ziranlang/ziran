"""Android 9 CPU access to single-layer images and opaque byte buffers."""

import ndk_hardwarebuffer_cases
import ndk_io
import ndk_mappings

SUITES = (ndk_hardwarebuffer_cases,)
INPUTS = (*SUITES, ndk_io, ndk_mappings)
MODULE_INPUTS = ndk_mappings.MODULE_INPUTS
LIBRARIES = dict.fromkeys(ndk_io.groups(SUITES), 'libnativewindow.so')


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
