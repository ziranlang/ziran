"""Resolver packet construction and question matching without network I/O."""

import ndk_io
import ndk_question_cases

SUITES = (ndk_question_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('zx-runtime/src/zx/value.c', 'zx-runner/src/platform/posix/host.c')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
