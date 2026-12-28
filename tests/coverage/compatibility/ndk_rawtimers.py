"""Check LP32 raw clock timers on the two Bionic targets exporting them."""

import ndk_clock_timers
import ndk_io
import ndk_machine
import ndk_rawtimer_cases

SUITES = (ndk_rawtimer_cases,)
INPUTS = (*SUITES, ndk_clock_timers, ndk_io, ndk_machine)
MODULE_INPUTS = ndk_machine.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
