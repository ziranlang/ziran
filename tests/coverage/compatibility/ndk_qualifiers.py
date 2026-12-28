"""Resource qualifiers available from libandroid on the physical API 28 Moto."""

import ndk_io
import ndk_qualifier_cases

SUITES = (ndk_qualifier_cases.Configuration(),)
INPUTS = (ndk_qualifier_cases, ndk_io)
LIBRARIES = dict.fromkeys(ndk_io.groups(SUITES), 'libandroid.so')


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
