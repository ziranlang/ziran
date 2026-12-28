"""Check the i686-only Bionic file advice export."""

import ndk_io
import ndk_rawadvice_cases
import ndk_storage_cases

SUITES = (ndk_rawadvice_cases,)
INPUTS = (*SUITES, ndk_io, ndk_storage_cases)
MODULE_INPUTS = ()
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


def check_inventory(pin):
    entries = [name for name in pin['symbols'] if '/libc.so:__fadvise64@' in name]
    if entries != ['i686-linux-android/libc.so:__fadvise64@@LIBC']:
        raise ValueError('Expected __fadvise64 exclusively on i686')
