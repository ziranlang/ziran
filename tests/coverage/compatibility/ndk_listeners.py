"""All Android listen checks, including stream backlog and datagram rejection."""

import ndk_partition
import ndk_sockets

part = ndk_partition.Partition(ndk_sockets, ndk_partition.SOCKET_LISTEN, include=True)
SUITES = (part,)
INPUTS = (ndk_partition, ndk_sockets, *ndk_sockets.INPUTS)
LIBRARIES = ndk_sockets.LIBRARIES
groups = part.groups
program = part.program
parse = part.parse
