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


# Metadata on symbolic links is filesystem-specific. Six groups also create hard links.
# Keep each symbol's entire set of postconditions together on every target.
LINK_METADATA = frozenset({'link', 'linkat', 'stat', 'stat64', 'lstat', 'lstat64', 'fstatat', 'fstatat64'})


class Partition:
    def __init__(self, *, link_metadata):
        self.link_metadata = link_metadata

    def declarations(self):
        for suite in SUITES:
            yield from suite.declarations()

    def checks(self):
        for suite in SUITES:
            for name, label, body in suite.checks():
                if (name in LINK_METADATA) == self.link_metadata:
                    yield name, label, body
