"""Android aligned allocation and ordinary heap operations on the same storage."""

import ndk_alignment_cases
import ndk_io

SUITES = (ndk_alignment_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
