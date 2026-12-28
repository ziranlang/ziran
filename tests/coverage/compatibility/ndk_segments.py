"""System V shared memory creation, attachment and detach in a private IPC namespace."""

import ndk_io
import ndk_mapped_ipc
import ndk_shm

SUITES = (ndk_shm.Partition(control=False),)
INPUTS = (ndk_shm, *ndk_shm.INPUTS)
MODULE_INPUTS = ndk_shm.MODULE_INPUTS
LIBRARIES = ndk_shm.LIBRARIES


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_mapped_ipc.program(SUITES, drop_privileges=True)


def parse(text):
    return ndk_io.parse(text, SUITES)
