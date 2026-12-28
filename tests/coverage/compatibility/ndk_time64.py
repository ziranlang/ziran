"""Bionic's LP32 calendar and timezone entry points with 64-bit seconds."""

import ndk_calendar
import ndk_io
import ndk_time64_cases

SUITES = (ndk_time64_cases,)
INPUTS = (*SUITES, ndk_io, ndk_calendar)
MODULE_INPUTS = ndk_calendar.MODULE_INPUTS
LIBRARIES = {}
HEADER = 'c44c9211b63b9c81b16a0f8062a021ebf8207aaa419fe3adad5d537936e9bb8b'


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
