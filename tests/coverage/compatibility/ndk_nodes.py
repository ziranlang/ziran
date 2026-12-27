"""Image file creation and named pipe lifetimes against static Bionic."""

import ndk_fifo_cases
import ndk_io

SUITES = (ndk_fifo_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
