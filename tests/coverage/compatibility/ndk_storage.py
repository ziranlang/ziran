"""Non-overlapping range, temporary file, transfer and descriptor-owner checks."""

import ndk_canonical_cases
import ndk_fdsan_cases
import ndk_io
import ndk_storage_cases
import ndk_temp_cases
import ndk_transfer_cases
import ndk_xattr_cases

SUITES = (ndk_storage_cases, ndk_temp_cases, ndk_transfer_cases, ndk_fdsan_cases,
          ndk_xattr_cases, ndk_canonical_cases)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
