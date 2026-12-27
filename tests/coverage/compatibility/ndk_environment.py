"""Process names and environment mutation against static Android libc."""

import ndk_io
import ndk_environment_cases

SUITES = (ndk_environment_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
