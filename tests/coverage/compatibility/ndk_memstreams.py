"""Memory streams, cookie streams and shared file descriptions."""

import ndk_cookie_cases
import ndk_io
import ndk_memstream_cases
import ndk_stream_fd_cases

SUITES = (ndk_memstream_cases, ndk_stream_fd_cases, ndk_cookie_cases)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
