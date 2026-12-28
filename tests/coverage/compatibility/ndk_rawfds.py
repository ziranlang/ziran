"""LP32 Bionic descriptor controls."""

import ndk_io
import ndk_rawfd_cases

SUITES = (ndk_rawfd_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ()
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
