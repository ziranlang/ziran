"""Check getrandom lengths and flags on each kernel."""

import ndk_entropy
import ndk_partition

part = ndk_partition.Partition(ndk_entropy, ndk_entropy.KERNEL_REQUESTS, include=True)
SUITES = (part,)
INPUTS = (ndk_partition, ndk_entropy, *ndk_entropy.INPUTS)
MODULE_INPUTS = ndk_entropy.MODULE_INPUTS
LIBRARIES = ndk_entropy.LIBRARIES
groups = part.groups
program = part.program
parse = part.parse
