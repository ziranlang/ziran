"""Check the named semaphore API against the Android C library."""

import ndk_io
import ndk_namedsem_cases

SUITES = (ndk_namedsem_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
