"""Check per-process resource limits and live descriptor admission against Bionic."""

import ndk_io
import ndk_limit_cases

SUITES = (ndk_limit_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/host/clib.c', 'modules/host/native.json', 'modules/host/native.c',
                 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
