"""Exercise Bionic ID setters and capability drops in a private user namespace."""

import ndk_credential_cases
import ndk_io
import ndk_mapped_ipc

SUITES = (ndk_credential_cases,)
INPUTS = (*SUITES, ndk_io, ndk_mapped_ipc)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_mapped_ipc.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


if __name__ == '__main__':
    import sys
    from ndk_children import observe
    from ndk_libc_reference import verify

    observe(lambda: verify(sys.modules[__name__]))
