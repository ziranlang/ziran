"""Whole-file and byte-range advisory locks across duplicate descriptors."""

import ndk_partition
import ndk_pipes

part = ndk_partition.Partition(ndk_pipes, ndk_partition.PIPE_TRANSFERS, include=False)
SUITES = (part,)
INPUTS = (ndk_partition, ndk_pipes, *ndk_pipes.INPUTS)
LIBRARIES = ndk_pipes.LIBRARIES
groups = part.groups
program = part.program
parse = part.parse
