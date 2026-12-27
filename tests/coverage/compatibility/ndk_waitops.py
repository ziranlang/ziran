"""Check descriptor waits, clocks and identity separately from epoll_pwait2."""

import ndk_partition
import ndk_readiness

part = ndk_partition.Partition(ndk_readiness, ndk_partition.READINESS, include=False)
SUITES = (part,)
INPUTS = (ndk_partition, ndk_readiness, *ndk_readiness.INPUTS)
MODULE_INPUTS = ndk_readiness.MODULE_INPUTS
LIBRARIES = ndk_readiness.LIBRARIES
groups = part.groups
program = part.program
parse = part.parse
