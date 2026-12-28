"""LP32 Bionic mmap2 offsets are in units of 4096 bytes."""

import ndk_io
import ndk_mapping_cases
import ndk_mappings
import ndk_rawmapping_cases

SUITES = (ndk_rawmapping_cases,)
INPUTS = (*SUITES, ndk_io, ndk_mapping_cases, ndk_mappings)
MODULE_INPUTS = ndk_mappings.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
