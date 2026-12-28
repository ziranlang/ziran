"""All inotify_add_watch checks including exclusive watch creation."""

import ndk_partition
import ndk_notify

part = ndk_partition.Partition(ndk_notify, ndk_partition.WATCH_CREATION, include=True)
SUITES = (part,)
INPUTS = (ndk_partition, ndk_notify, *ndk_notify.INPUTS)
LIBRARIES = ndk_notify.LIBRARIES
groups = part.groups
program = part.program
parse = part.parse
