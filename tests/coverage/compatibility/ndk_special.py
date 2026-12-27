"""Measure integer-order Bessel functions against the pinned Bionic libm."""

import ndk_bessel_cases
import ndk_io

SUITES = (ndk_bessel_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {name: 'libm.so' for name, _, _ in ndk_bessel_cases.checks()}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
