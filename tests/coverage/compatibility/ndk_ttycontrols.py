"""Check all terminal controls affected by slave-side ioctl permissions."""

import ndk_partition
import ndk_terminals

part = ndk_partition.Partition(ndk_terminals, ndk_terminals.SLAVE_CONTROLS, include=True)
SUITES = (part,)
INPUTS = (ndk_partition, ndk_terminals, *ndk_terminals.INPUTS)
MODULE_INPUTS = ndk_terminals.MODULE_INPUTS
LIBRARIES = ndk_terminals.LIBRARIES
groups = part.groups
program = part.program
parse = part.parse
