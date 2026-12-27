"""Linux pipe transfers and advisory locking against static Android libc."""

import ndk_io
import ndk_file_locks
import ndk_splice_cases

SUITES = (ndk_splice_cases, ndk_file_locks)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
