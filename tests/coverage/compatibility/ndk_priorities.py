"""Compare normal, real-time and invalid scheduler policies."""

import ndk_io
import ndk_priority_cases

SUITES = (ndk_priority_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
