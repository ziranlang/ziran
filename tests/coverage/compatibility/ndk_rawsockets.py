"""LP32 Bionic socket and connect entry points."""

import ndk_io
import ndk_rawsocket_cases

SUITES = (ndk_rawsocket_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ()
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
