"""Compare system(3) wait statuses without accepting commands from the caller."""

import ndk_io
import ndk_system_cases

SUITES = (ndk_system_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
