"""Path and descriptor configuration, including non-terminal descriptors."""

import ndk_io
import ndk_path_limit_cases

SUITES = (ndk_path_limit_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
