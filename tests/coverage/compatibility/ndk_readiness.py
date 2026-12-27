"""Android readiness, waits and caller identity on real host clocks."""

import ndk_channel_cases
import ndk_clock_cases
import ndk_epoll_cases
import ndk_identity_cases
import ndk_io
import ndk_poll_cases
import ndk_sigwait_cases
import ndk_wait_cases

SUITES = (ndk_channel_cases, ndk_poll_cases, ndk_epoll_cases, ndk_clock_cases, ndk_wait_cases,
          ndk_identity_cases, ndk_sigwait_cases)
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
