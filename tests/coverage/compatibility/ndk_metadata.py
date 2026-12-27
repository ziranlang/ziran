"""Bionic file ownership and extended metadata in the private namespace."""

import ndk_io
import ndk_owner_cases
import ndk_statx_cases

SUITES = (ndk_owner_cases, ndk_statx_cases)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/host/clib.c', 'modules/host/native.json', 'modules/host/native.c',
                 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
