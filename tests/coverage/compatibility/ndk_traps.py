"""Measure explicit exception delivery on the two trap-capable x86 ABIs."""

import ndk_io
import ndk_trap_cases

SUITES = (ndk_trap_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {name: 'libm.so' for name, _, _ in ndk_trap_cases.checks()}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
