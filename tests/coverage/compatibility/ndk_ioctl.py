"""Descriptor controls against pinned Android libc and private terminal masters."""

import ndk_io
import ndk_ioctl_cases
import ndk_terminals

SUITES = (ndk_ioctl_cases,)
INPUTS = (*SUITES, ndk_io, ndk_terminals)
MODULE_INPUTS = ndk_terminals.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
