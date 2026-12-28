"""Check LP32 Bionic syscall entry points against the public wrappers."""

import ndk_io
import ndk_machine
import ndk_rawcall_cases

SUITES = (ndk_rawcall_cases,)
INPUTS = (*SUITES, ndk_io, ndk_machine)
MODULE_INPUTS = ndk_machine.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
