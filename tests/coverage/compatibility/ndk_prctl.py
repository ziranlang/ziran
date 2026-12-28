"""Calling-thread name control on the Android C surface."""

import ndk_io
import ndk_machine
import ndk_prctl_cases

SUITES = (ndk_prctl_cases,)
INPUTS = (*SUITES, ndk_io, ndk_machine)
MODULE_INPUTS = ndk_machine.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
