"""Numeric Internet addresses against Bionic without network access."""

import ndk_io
import ndk_numeric_cases

SUITES = (ndk_numeric_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
