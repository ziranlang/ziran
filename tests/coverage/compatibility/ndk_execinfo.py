"""Exercise Bionic stack unwinding and static address rendering."""

import ndk_execinfo_cases
import ndk_io
import ndk_unwind_reference

SUITES = (ndk_execinfo_cases,)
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
