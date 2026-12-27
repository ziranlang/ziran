"""Length and distance encoding with the two libz data exports."""

import ndk_codetable_cases
import ndk_io
import ndk_zlib

SUITES = (ndk_codetable_cases,)
INPUTS = (*SUITES, ndk_io, ndk_zlib)
MODULE_INPUTS = ndk_zlib.MODULE_INPUTS
ARCHIVES = ndk_zlib.ARCHIVES
build = ndk_zlib.build


def groups():
    return ndk_io.groups(SUITES)


LIBRARIES = dict.fromkeys(groups(), 'libz.so')


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
