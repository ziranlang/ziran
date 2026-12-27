"""Bionic character flags, stream objects and thread state across a yield."""

import ndk_io
import ndk_libstate_cases

SUITES = (ndk_libstate_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/host/clib.c', 'modules/host/process_info.h', 'modules/host/native.json',
                 'modules/host/native.c', 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
