"""Bionic page protection, residency and locking checks."""

import ndk_io
import ndk_mappings
import ndk_page_cases

SUITES = (ndk_page_cases,)
INPUTS = (*SUITES, ndk_io, ndk_mappings)
MODULE_INPUTS = ndk_mappings.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


if __name__ == '__main__':
    import sys
    from ndk_children import observe
    from ndk_libc_reference import verify

    observe(lambda: verify(sys.modules[__name__]))
