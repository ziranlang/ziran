"""Exercise Bionic sessions and job control without using a host terminal."""

import ndk_group_cases
import ndk_io
import ndk_session_tty_cases

SUITES = (ndk_group_cases, ndk_session_tty_cases)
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
    from ndk_children import observe
    from ndk_libc_reference import verify

    observe(lambda: verify(sys.modules[__name__]))
