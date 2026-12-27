"""Android network database and local interface postconditions without traffic."""

import ndk_database_cases
import ndk_interface_cases
import ndk_io

SUITES = (ndk_database_cases, ndk_interface_cases)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/host/clib.c', 'modules/host/interfaces.h', 'modules/host/native.json',
                 'modules/host/native.c', 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
