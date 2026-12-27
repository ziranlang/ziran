"""Local socket pairs and message boundaries against Android libc."""

import ndk_io
import ndk_socket_cases
import ndk_socket_names

SUITES = (ndk_socket_cases, ndk_socket_names)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
