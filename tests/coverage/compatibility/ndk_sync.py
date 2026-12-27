"""Single-caller pthread, C11 and semaphore operations in the executing image."""

import ndk_io
import ndk_lock_cases
import ndk_semaphore_cases
import ndk_thread_cases

SUITES = (ndk_lock_cases, ndk_semaphore_cases, ndk_thread_cases)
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
