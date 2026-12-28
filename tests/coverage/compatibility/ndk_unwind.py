"""Run Android unwinder checks without treating a linked image as a pass."""

import ndk_io
import ndk_unwind_cases
import ndk_unwind_reference

SUITES = (ndk_unwind_cases,)
INPUTS = (*SUITES, ndk_io, ndk_unwind_reference)
ARCHIVES = ndk_unwind_reference.ARCHIVES
build = ndk_unwind_reference.build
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
