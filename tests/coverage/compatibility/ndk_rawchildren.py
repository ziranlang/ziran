"""Observe LP32 child exit and raw kernel wait operations in isolation."""

import ndk_child_cases
import ndk_io
import ndk_rawchildren_cases

SUITES = (ndk_rawchildren_cases,)
INPUTS = (*SUITES, ndk_child_cases, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
