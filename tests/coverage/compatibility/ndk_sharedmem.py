"""Native Android shared memory byte counts, permissions and aliasing."""

import ndk_io
import ndk_mappings
import ndk_sharedmem_cases

SUITES = (ndk_sharedmem_cases,)
INPUTS = (*SUITES, ndk_io, ndk_mappings)
MODULE_INPUTS = ndk_mappings.MODULE_INPUTS
LIBRARIES = dict.fromkeys(ndk_io.groups(SUITES), 'libandroid.so')


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
