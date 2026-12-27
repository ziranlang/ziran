"""Check System V semaphore operations against static Bionic in a private IPC namespace."""

import ndk_io
import ndk_private_ipc
import ndk_sem_cases

SUITES = (ndk_sem_cases,)
INPUTS = (*SUITES, ndk_io, ndk_private_ipc)
MODULE_INPUTS = ('modules/time/clock-host.c', 'modules/time/clock-host.h', 'modules/time/native.json',
                 'modules/host/clib.c', 'modules/host/native.json', 'modules/host/native.c',
                 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_private_ipc.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
