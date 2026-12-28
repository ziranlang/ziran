"""Check live heap accounting and purge behavior in pinned Bionic processes."""

import ndk_heap_cases
import ndk_io
import ndk_usable_cases

SUITES = (ndk_heap_cases,)
INPUTS = (*SUITES, ndk_io, ndk_usable_cases)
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
