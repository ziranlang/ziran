"""Bionic mask operations, synchronous signal delivery and nonlocal jumps."""

import ndk_io
import ndk_jump_cases
import ndk_mask_cases

SUITES = (ndk_mask_cases, ndk_jump_cases)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
