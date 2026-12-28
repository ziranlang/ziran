"""LP32 Bionic socket creation and argument rejection."""

import ndk_partition
import ndk_rawsockets

part = ndk_partition.Partition(ndk_rawsockets, {'__socket'}, include=True)
SUITES = (part,)
INPUTS = (ndk_partition, ndk_rawsockets, *ndk_rawsockets.INPUTS)
LIBRARIES = ndk_rawsockets.LIBRARIES
MODULE_INPUTS = ndk_rawsockets.MODULE_INPUTS
groups = part.groups
program = part.program
parse = part.parse
