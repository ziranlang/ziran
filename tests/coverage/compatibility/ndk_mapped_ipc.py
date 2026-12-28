"""Use a private IPC namespace with the caller's own IDs for IPC_SET checks."""

import ndk_io


MAP_IDS = '''
#ifdef __BIONIC__
#include <fcntl.h>
static int write_map(const char *path, const char *text) {
    int fd = open(path, O_WRONLY);
    if (fd < 0) return 0;
    size_t size = strlen(text);
    ssize_t written = write(fd, text, size);
    return !close(fd) && written == (ssize_t)size;
}
static int map_id(const char *path, unsigned id) {
    char line[64];
    snprintf(line, sizeof line, "%u %u 1", id, id);
    return write_map(path, line);
}
#endif'''


def program(suites, *, drop_privileges=False):
    # Each reference enters its own user and IPC namespaces before touching
    # any IPC objects. IPC_SET requires the caller's UID and GID to be mapped.
    source = ndk_io.program(suites)
    start = 'int main(void) {'
    if source.count(start) != 1:
        raise ValueError('Missing IPC probe entry point')
    # A new user namespace grants CAP_IPC_OWNER. Drop the temporary
    # capabilities after mapping IDs to exercise permission denials.
    drop = """
    struct __user_cap_header_struct header = {_LINUX_CAPABILITY_VERSION_3, 0};
    struct __user_cap_data_struct empty[_LINUX_CAPABILITY_U32S_3] = {0};
    if (capset(&header, empty)) return 85;""" if drop_privileges else ''
    if drop_privileges:
        source = source.replace(start, '#ifdef __BIONIC__\n#include <sys/capability.h>\n#endif\n' + start)
    return source.replace(start, start + '''
#ifdef __BIONIC__
    unsigned uid = getuid(), gid = getgid();
    if (unshare(CLONE_NEWUSER | CLONE_NEWIPC)) return 80;
    if (!map_id("/proc/self/uid_map", uid) || !write_map("/proc/self/setgroups", "deny") ||
        !map_id("/proc/self/gid_map", gid) || getuid() != uid || getgid() != gid) return 84;''' + drop + '''
#endif''')


# This is the observed IPC_64 incompatibility on the IA32 Linux host. Only
# these exact postconditions succeed. A different failure requires investigation.
IA32_SUCCESSES = {
    'shmctl': {'invalid command preserves contents'},
    'msgctl': {'empty queue metadata and owner', 'IPC_SET rejects null metadata without losing data',
               'IPC_STAT rejects null metadata without losing data', 'invalid control preserves pending payload'},
    'semctl': {'invalid index -1', 'invalid index 3', 'negative set identifier', 'unknown command',
               'IPC_STAT rejects null data', 'IPC_SET rejects null data'},
}


def check_ia32_diagnostic(probe, text):
    if not isinstance(text, str):
        raise ValueError('Missing i686 IPC control diagnostic')
    values = probe.parse(text)
    for name, cases in probe.groups().items():
        passed = {label for label, ok in zip(cases, values[name], strict=True) if ok}
        if passed != IA32_SUCCESSES[name] or len(passed) == len(cases):
            raise ValueError(f'Unexpected i686 IPC control diagnostic for {name}')
