"""Measure the allocation-size contract independently of allocator statistics."""

import ndk_io
import ndk_usable_cases

SUITES = (ndk_usable_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('zx-runtime/src/zx/memory.h', 'src/compiler/frontends/c99/lower.c')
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
