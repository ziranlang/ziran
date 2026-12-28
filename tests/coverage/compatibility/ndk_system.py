"""Compare system(3) wait statuses without accepting commands from the caller."""

import ndk_io
import ndk_system_cases

SUITES = (ndk_system_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


if __name__ == '__main__':
    import sys
    import ndk_children
    import ndk_guest_checks
    import ndk_libc_reference

    probe = sys.modules[__name__]
    ndk_children.observe(lambda: ndk_libc_reference.verify(probe))
    if sys.argv[1:] != ['--observe']:
        ndk_guest_checks.verify(probe)
