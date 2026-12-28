"""Observe the startup vector, thread name and exported environment in Bionic."""

import ndk_auxv_cases
import ndk_environ_cases
import ndk_io
import ndk_prctl_cases
import ndk_process_state_cases

SUITES = (ndk_process_state_cases,)
INPUTS = (*SUITES, ndk_auxv_cases, ndk_environ_cases, ndk_prctl_cases, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


if __name__ == '__main__':
    import os
    import sys
    from ndk_children import observe
    from ndk_libc_reference import verify

    os.environ['ZIRAN_NDK_TEST'] = 'api35'
    os.environ.pop('ZIRAN_NDK_ABSENT', None)
    observe(lambda: verify(sys.modules[__name__]))
