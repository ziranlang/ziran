"""Android libz gzip file operations, including compressed and transparent streams."""

import ndk_gzip_cases
import ndk_io
import ndk_zlib

SUITES = (ndk_gzip_cases,)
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
