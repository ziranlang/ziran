"""Bionic setlogmask behavior in a single process."""

import ndk_io
import ndk_logmask_cases

SUITES = (ndk_logmask_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
