"""Bionic errx output, cleanup and termination."""

import ndk_fatal

SUITES = (ndk_fatal,)
LIBRARIES = {}
probe = ndk_fatal.Fatal('errx')
groups = probe.groups
program = probe.program
parse = probe.parse
