"""Bionic LP32 caller-buffer path splitting, including size queries."""

import ndk_io
import ndk_pathpart_cases

SUITES = (ndk_pathpart_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ()
LIBRARIES = {}
HEADER = '8407fc6174e95c9e5ab0b0b02429100b72c05a9e44ccd2a18a46efd7dfd14b04'


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
