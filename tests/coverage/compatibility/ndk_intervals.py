"""Check process interval timer behavior against static Bionic."""

import ndk_interval_cases
import ndk_io

SUITES = (ndk_interval_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/time/clock-host.c', 'modules/time/clock-host.h', 'modules/time/native.json',
                 'modules/host/clib.c', 'modules/host/native.json', 'modules/host/native.c',
                 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
