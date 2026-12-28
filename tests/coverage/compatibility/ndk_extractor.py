"""Exercise the media extractor independently of the metadata-only capture."""

import ndk_extractor_cases
import ndk_io

SUITES = (ndk_extractor_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = dict.fromkeys(ndk_io.groups(SUITES), 'libmediandk.so')


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
