"""Bionic regular expression compilation, execution, diagnostics and lifetime."""

import ndk_io
import ndk_regex_cases

SUITES = (ndk_regex_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/text/regex.h',)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
