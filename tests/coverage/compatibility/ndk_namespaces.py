"""Exercise namespace operations inside the reference process's private namespaces."""

import ndk_io
import ndk_namespace_cases
import ndk_private_ipc

SUITES = (ndk_namespace_cases,)
INPUTS = (*SUITES, ndk_io, ndk_private_ipc)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_private_ipc.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


if __name__ == '__main__':
    import sys
    from ndk_children import observe
    from ndk_libc_reference import verify

    observe(lambda: verify(sys.modules[__name__]))
