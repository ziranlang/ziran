"""Check storage independent of kernel-specific range and attribute behavior."""

import ndk_partition
import ndk_storage

part = ndk_partition.Partition(ndk_storage, ndk_partition.STORAGE, include=False)
SUITES = (part,)
INPUTS = (ndk_partition, ndk_storage, *ndk_storage.INPUTS)
LIBRARIES = ndk_storage.LIBRARIES
groups = part.groups
program = part.program
parse = part.parse
