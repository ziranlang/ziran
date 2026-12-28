"""Exercise Android media data source callbacks through WAV extraction."""

import ndk_datasource_cases
import ndk_io

SUITES = (ndk_datasource_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = dict.fromkeys(ndk_io.groups(SUITES), 'libmediandk.so')


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
