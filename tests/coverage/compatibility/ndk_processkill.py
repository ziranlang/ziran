"""All kill checks, including real-time delivery to two consumers."""

import ndk_partition
import ndk_senders

part = ndk_partition.Partition(ndk_senders, ndk_partition.PROCESS_SIGNAL, include=True)
SUITES = (part,)
INPUTS = (ndk_partition, ndk_senders, *ndk_senders.INPUTS)
MODULE_INPUTS = ndk_senders.MODULE_INPUTS
LIBRARIES = ndk_senders.LIBRARIES
groups = part.groups
program = part.program
parse = part.parse
