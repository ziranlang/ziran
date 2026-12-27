"""Check resolver state and query construction without sending a DNS request."""

import ndk_io
import ndk_question_cases
import ndk_state_cases

SUITES = (ndk_state_cases,)
INPUTS = (*SUITES, ndk_io, ndk_question_cases)
MODULE_INPUTS = ('zx-runtime/src/zx/value.c', 'zx-runner/src/platform/posix/host.c')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
