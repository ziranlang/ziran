"""Android shared engine interface discovery, with separate library attribution."""

import ndk_engine_cases
import ndk_io

SUITES = (ndk_engine_cases,)
INPUTS = (ndk_engine_cases, ndk_io)


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


LIBRARIES = {name: {'sl': 'libOpenSLES.so', 'xa': 'libOpenMAXAL.so'}[name[:2].lower()] for name in groups()}
