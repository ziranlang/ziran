"""File, directory and timestamp postconditions against the pinned Android libc."""

import ndk_at_cases
import ndk_dirs_cases
import ndk_fd_cases
import ndk_filetime_cases
import ndk_fts_cases
import ndk_glob_cases
import ndk_io
import ndk_paths_cases
import ndk_walk_cases

SUITES = (ndk_paths_cases, ndk_dirs_cases, ndk_fd_cases, ndk_at_cases, ndk_filetime_cases,
          ndk_glob_cases, ndk_walk_cases, ndk_fts_cases)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)
