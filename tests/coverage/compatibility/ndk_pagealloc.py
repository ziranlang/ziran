"""LP32-only page-aligned allocator exports from the pinned libc archive."""

import ndk_io
import ndk_machine
import ndk_pagealloc_cases
import ndk_usable

SUITES = (ndk_pagealloc_cases,)
INPUTS = (*SUITES, ndk_io, ndk_machine, ndk_usable)
MODULE_INPUTS = (*ndk_machine.MODULE_INPUTS, *ndk_usable.MODULE_INPUTS)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
