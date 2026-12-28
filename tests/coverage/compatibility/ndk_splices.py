"""All three pipe transfer exports including invalid flags."""

import ndk_partition
import ndk_pipes

part = ndk_partition.Partition(ndk_pipes, ndk_partition.PIPE_TRANSFERS, include=True)
SUITES = (part,)
INPUTS = (ndk_partition, ndk_pipes, *ndk_pipes.INPUTS)
LIBRARIES = ndk_pipes.LIBRARIES
groups = part.groups
program = part.program
parse = part.parse
