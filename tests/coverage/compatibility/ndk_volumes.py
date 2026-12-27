"""Compare both Android filesystem statistics layouts across paths and descriptors."""

import ndk_io
import ndk_machine
import ndk_volume_cases

SUITES = (ndk_volume_cases,)
INPUTS = (*SUITES, ndk_io, ndk_machine)
MODULE_INPUTS = ndk_machine.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
