"""Descriptor timers and readiness against Bionic and real clocks."""

import ndk_io
import ndk_timer_cases

SUITES = (ndk_timer_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/time/clock-host.c', 'modules/time/clock-host.h', 'modules/time/native.json',
                 'modules/host/clib.c', 'modules/host/native.json', 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
