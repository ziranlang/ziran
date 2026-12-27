"""File operations independent of hard links and symlink metadata."""

import ndk_files
import ndk_io

SUITES = (ndk_files.Partition(link_metadata=False),)
INPUTS = (ndk_files, *ndk_files.INPUTS)
LIBRARIES = ndk_files.LIBRARIES


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
