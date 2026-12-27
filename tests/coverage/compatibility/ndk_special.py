"""Measure integer-order Bessel functions, locale data, signal and DNS names on Bionic."""

import ndk_bessel_cases
import ndk_io
import ndk_langinfo_cases
import ndk_names_cases
import ndk_presentation_cases
import ndk_resolver_cases

SUITES = (ndk_bessel_cases, ndk_langinfo_cases, ndk_names_cases, ndk_resolver_cases,
          ndk_presentation_cases)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {name: 'libm.so' for name, _, _ in ndk_bessel_cases.checks()}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
