"""ARMv7-only Bionic atomic operations on aligned 32-bit words."""

import ndk_armatomics_cases
import ndk_io

SUITES = (ndk_armatomics_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ()
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
