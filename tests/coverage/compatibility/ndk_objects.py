"""Exercise Bionic file actions, message catalogs, converters and saved random state."""

import ndk_actions
import ndk_iconv_cases
import ndk_io
import ndk_random_cases

SUITES = (ndk_actions, ndk_iconv_cases, ndk_random_cases)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
