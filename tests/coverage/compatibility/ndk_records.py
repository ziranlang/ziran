"""Measure DNS wire records and seeded generator sequences without network I/O."""

import ndk_dns_cases
import ndk_io
import ndk_sequence_cases

SUITES = (ndk_dns_cases, ndk_sequence_cases)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
