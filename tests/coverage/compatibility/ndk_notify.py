"""Static Bionic reference for inotify descriptors, watches and queued file events."""

import ndk_io
import ndk_notify_cases

SUITES = (ndk_notify_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
