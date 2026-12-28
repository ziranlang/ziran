"""Android resource selection independently of the existing field access benchmark."""

import ndk_configmatch_cases
import ndk_io

SUITES = (ndk_configmatch_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = dict.fromkeys(ndk_io.groups(SUITES), 'libandroid.so')


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
