"""Android strptime and the explicit locale ABI entry point."""

import ndk_io
import ndk_calendar_cases

SUITES = (ndk_calendar_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
