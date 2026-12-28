"""Thread-directed and queued signals sent to the caller."""

import ndk_partition
import ndk_senders

part = ndk_partition.Partition(ndk_senders, ndk_partition.PROCESS_SIGNAL, include=False)
SUITES = (part,)
INPUTS = (ndk_partition, ndk_senders, *ndk_senders.INPUTS)
MODULE_INPUTS = ndk_senders.MODULE_INPUTS
LIBRARIES = ndk_senders.LIBRARIES
groups = part.groups
program = part.program
parse = part.parse
