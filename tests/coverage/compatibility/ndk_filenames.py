"""Name-only temporary file APIs and IPC keys from file metadata."""

import ndk_filename_cases
import ndk_io

SUITES = (ndk_filename_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
