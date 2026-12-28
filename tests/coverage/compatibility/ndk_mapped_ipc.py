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


def program(suites):
    # Each reference enters its own user and IPC namespaces before touching
    # any IPC objects. IPC_SET requires the caller's UID and GID to be mapped.
    source = ndk_io.program(suites)
    start = 'int main(void) {'
    if source.count(start) != 1:
        raise ValueError('Missing IPC probe entry point')
    return source.replace(start, start + '''
#ifdef __BIONIC__
    unsigned uid = getuid(), gid = getgid();
    if (unshare(CLONE_NEWUSER | CLONE_NEWIPC)) return 80;
    if (!map_id("/proc/self/uid_map", uid) || !write_map("/proc/self/setgroups", "deny") ||
        !map_id("/proc/self/gid_map", gid) || getuid() != uid || getgid() != gid) return 84;
#endif''')
