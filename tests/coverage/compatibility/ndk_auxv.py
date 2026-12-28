"""Auxiliary vector lookup for process credentials and kernel configuration."""

import ndk_auxv_cases
import ndk_io
import ndk_machine

SUITES = (ndk_auxv_cases,)
INPUTS = (*SUITES, ndk_io, ndk_machine)
MODULE_INPUTS = ndk_machine.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
