"""Keep every postcondition for a given export in the same timed program."""

import ndk_io


# The Moto kernel lacks close_range and epoll_pwait2. Its filesystem and
# vector I/O also differ from the pinned x86 references. Do not weaken or
# omit any of these cases when capturing the other groups on ARMv7.
STORAGE = frozenset({
    'android_fdsan_get_owner_tag', 'close_range', 'copy_file_range', 'fgetxattr',
    'flistxattr', 'listxattr', 'llistxattr', 'posix_fadvise', 'posix_fadvise64',
    'pwritev2', 'pwritev64v2', 'setxattr',
})
READINESS = frozenset({'epoll_pwait2', 'epoll_pwait2_64'})

# The Moto rejects a datagram listener differently and accepts different
# splice flags. Keep the successful paths for those same exports with them.
SOCKET_LISTEN = frozenset({'listen'})
PIPE_TRANSFERS = frozenset({'splice', 'tee', 'vmsplice'})

# Android 9 differs on delivery of real-time signals via kill and on
# IN_MASK_CREATE when a watch already exists. Keep each full export intact.
PROCESS_SIGNAL = frozenset({'kill'})
WATCH_CREATION = frozenset({'inotify_add_watch'})


class Partition:
    def __init__(self, probe, names, *, include):
        self.probe = probe
        self.names = names
        self.include = include

    def declarations(self):
        for suite in self.probe.SUITES:
            yield from suite.declarations()

    def checks(self):
        for suite in self.probe.SUITES:
            for name, label, body in suite.checks():
                if (name in self.names) == self.include:
                    yield name, label, body

    def groups(self):
        return ndk_io.groups((self,))

    def program(self):
        return ndk_io.program((self,))

    def parse(self, text):
        return ndk_io.parse(text, (self,))
