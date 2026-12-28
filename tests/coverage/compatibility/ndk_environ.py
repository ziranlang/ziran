"""Observe inherited and image-local assignments via Bionic's environ vector."""

import ndk_environ_cases
import ndk_io

SUITES = (ndk_environ_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/process/command-host.c', 'modules/process/service.json')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
