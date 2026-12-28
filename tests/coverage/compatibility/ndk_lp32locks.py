"""Bionic LP32 mutex and condition variable timeouts."""

import ndk_io
import ndk_lock_cases
import ndk_lp32locks_cases
import ndk_sync

SUITES = (ndk_lp32locks_cases,)
INPUTS = (*SUITES, ndk_io, ndk_lock_cases, ndk_sync)
MODULE_INPUTS = ndk_sync.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
