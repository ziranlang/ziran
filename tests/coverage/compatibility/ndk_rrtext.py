"""DNS resource record presentation from parsed messages and separate fields."""

import ndk_io
import ndk_rrtext_cases

SUITES = (ndk_rrtext_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/time/tzif.h', 'modules/time/zone.h', 'modules/time/gregorian.h')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
