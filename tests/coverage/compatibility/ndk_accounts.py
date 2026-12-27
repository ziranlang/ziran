"""Application and built-in user and group lookups against static Bionic."""

import ndk_account_cases
import ndk_io

SUITES = (ndk_account_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
