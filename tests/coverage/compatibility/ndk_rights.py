"""Compare Unix descriptor passing against the static Android libc archives."""

import sys
import ndk_io
import ndk_mappings

SUITES = (sys.modules[__name__],)
INPUTS = (ndk_io, ndk_mappings)
MODULE_INPUTS = ndk_mappings.MODULE_INPUTS
LIBRARIES = {}


def declarations():
    yield '''#include <fcntl.h>
#include <sys/socket.h>
#include <sys/mman.h>
#include <unistd.h>

/* Three slots leave room to test partial delivery, including on LP64 where
 * padding after a single descriptor can fit a second descriptor. */
union control_data { size_t align; unsigned char bytes[CMSG_SPACE(3 * sizeof(int))]; };
static int give(int socket, const char *data, int *fds, size_t count) {
    union control_data control = {0};
    struct msghdr msg = {0};
    struct iovec v = {(void *)data, strlen(data)};
    msg.msg_iov = &v;
    msg.msg_iovlen = 1;
    msg.msg_control = control.bytes;
    msg.msg_controllen = CMSG_SPACE(count * sizeof(int));
    struct cmsghdr *c = CMSG_FIRSTHDR(&msg);
    c->cmsg_level = SOL_SOCKET;
    c->cmsg_type = SCM_RIGHTS;
    c->cmsg_len = CMSG_LEN(count * sizeof(int));
    memcpy(CMSG_DATA(c), fds, count * sizeof(int));
    return sendmsg(socket, &msg, 0);
}

static int take(int socket, const char *data, int flags, int capacity, int want, int truncated, int *fds) {
    union control_data control = {0};
    char text[16] = {0};
    struct iovec v = {text, sizeof(text)};
    struct msghdr msg = {0};
    msg.msg_iov = &v;
    msg.msg_iovlen = 1;
    msg.msg_control = capacity ? control.bytes : NULL;
    msg.msg_controllen = capacity ? CMSG_LEN(capacity * sizeof(int)) : 0;
    int n = recvmsg(socket, &msg, flags);
    if (n != (int)strlen(data) || memcmp(text, data, n) || !!(msg.msg_flags & MSG_CTRUNC) != truncated) return 0;
    struct cmsghdr *c = CMSG_FIRSTHDR(&msg);
    if (!want) return !c && !msg.msg_controllen;
    if (!c || c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS ||
        c->cmsg_len != CMSG_LEN(want * sizeof(int)) || CMSG_NXTHDR(&msg, c)) return 0;
    memcpy(fds, CMSG_DATA(c), want * sizeof(int));
    for (int i = 0; i < want; ++i) {
        int expected = flags & MSG_CMSG_CLOEXEC ? FD_CLOEXEC : 0;
        if (fcntl(fds[i], F_GETFD) != expected) return 0;
    }
    return 1;
}

static int read_byte(int fd, char expected) {
    char ch = 0;
    return read(fd, &ch, 1) == 1 && ch == expected;
}

static int at_end(int fd) {
    char ch;
    return read(fd, &ch, 1) == 0;
}'''


def checks():
    tests = (
        ('sendmsg', 'file survives close and descriptor reuse', '''
            int file = open("transfer", O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
            if (file < 0 || unlink("transfer") || write(file, "ABC", 3) != 3 || lseek(file, 1, SEEK_SET) != 1) return 31;
            if (give(s[0], "f", &file, 1) != 1 || close(file)) return 32;
            int reused = dup(s[0]);
            ok = reused == file && take(s[1], "f", 0, 1, 1, 0, got) && got[0] != reused &&
                 read_byte(got[0], 'B') && read_byte(got[0], 'C') && at_end(got[0]) && !close(got[0]);
            if (close(reused)) return 33;'''),
        ('sendmsg', 'three aliases share offset, not descriptor flags', '''
            int file = open("aliases", O_RDWR | O_CREAT | O_EXCL, 0600);
            if (file < 0 || unlink("aliases") || write(file, "abcdef", 6) != 6 || lseek(file, 0, SEEK_SET)) return 34;
            int files[] = {file, file, file};
            ok = give(s[0], "xyz", files, 3) == 3 && take(s[1], "xyz", MSG_CMSG_CLOEXEC, 3, 3, 0, got) &&
                 got[0] != got[1] && got[1] != got[2] && got[0] != got[2] && !fcntl(file, F_GETFD) &&
                 read_byte(got[0], 'a') && read_byte(file, 'b') && read_byte(got[2], 'c') && read_byte(got[1], 'd') &&
                 !close(got[0]) && !close(got[1]) && !close(got[2]);
            if (close(file)) return 35;'''),
        ('recvmsg', 'passed memfd retains mappings and write seals', '''
            size_t page = getpagesize();
            int file = memfd_create("passed", MFD_CLOEXEC | MFD_ALLOW_SEALING);
            if (file < 0 || ftruncate(file, page)) return 38;
            char *a = mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
            if (a == MAP_FAILED || give(s[0], "map", &file, 1) != 3 || close(file)) return 39;
            a[7] = 'q';
            if (!take(s[1], "map", MSG_CMSG_CLOEXEC, 1, 1, 0, got)) return 40;
            int fd = got[0];
            char *b = mmap(NULL, page, PROT_READ, MAP_SHARED, fd, 0);
            if (b == MAP_FAILED) return 41;
            ok = b[7] == 'q' && pwrite(fd, "ab", 2, 6) == 2 && a[6] == 'a' && a[7] == 'b' &&
                 !fcntl(fd, F_ADD_SEALS, F_SEAL_FUTURE_WRITE) && pwrite(fd, "c", 1, 6) == -1 && errno == EPERM;
            a[6] = 'z';
            if (close(fd) || munmap(a, page)) return 42;
            ok = ok && b[6] == 'z' && b[7] == 'b';
            if (munmap(b, page)) return 43;'''),
        ('sendmsg', 'bad second descriptor queues nothing', '''
            int files[] = {p[1], -1};
            char data = 0;
            errno = 0;
            ok = give(s[0], "bad", files, 2) == -1 && errno == EBADF &&
                 recv(s[1], &data, 1, MSG_DONTWAIT) == -1 && errno == EAGAIN;'''),
        ('sendmsg', 'closing receiver releases queued writer', '''
            ok = give(s[0], "pending", p + 1, 1) == 7 && !close(p[1]) && !close(s[1]) && at_end(p[0]);
            p[1] = s[1] = -1;'''),
        ('recvmsg', 'peek installs an independent alias', '''
            int again[3];
            ok = give(s[0], "abc", p + 1, 1) == 3 && !close(p[1]) &&
                 take(s[1], "abc", MSG_PEEK, 1, 1, 0, got) &&
                 take(s[1], "abc", MSG_CMSG_CLOEXEC, 1, 1, 0, again) && got[0] != again[0] &&
                 write(got[0], "x", 1) == 1 && !close(got[0]) && read_byte(p[0], 'x') &&
                 write(again[0], "y", 1) == 1 && !close(again[0]) && read_byte(p[0], 'y') && at_end(p[0]);
            p[1] = -1;'''),
        ('recvmsg', 'short control drops extra writers', '''
            int writers[] = {p[1], p[1], p[1]};
            ok = give(s[0], "one", writers, 3) == 3 && !close(p[1]) && take(s[1], "one", 0, 1, 1, 1, got) &&
                 write(got[0], "z", 1) == 1 && !close(got[0]) && read_byte(p[0], 'z') && at_end(p[0]);
            p[1] = -1;'''),
        ('recvmsg', 'missing control drops writer', '''
            ok = give(s[0], "none", p + 1, 1) == 4 && !close(p[1]) &&
                 take(s[1], "none", 0, 0, 0, 1, got) && at_end(p[0]);
            p[1] = -1;'''),
        ('recvmsg', 'plain read consumes the rights only once', '''
            ok = give(s[0], "uv", p + 1, 1) == 2 && !close(p[1]) && read_byte(s[1], 'u') && at_end(p[0]) &&
                 write(s[0], "w", 1) == 1 && take(s[1], TYPE == SOCK_STREAM ? "vw" : "w", 0, 1, 0, 0, got);
            p[1] = -1;'''),
    )
    for kind in ('SOCK_STREAM', 'SOCK_DGRAM', 'SOCK_SEQPACKET'):
        if kind == 'SOCK_STREAM':
            special = ('stream ends read after rights', '''
                ok = write(s[0], "before", 6) == 6 && give(s[0], "fd", p + 1, 1) == 2 &&
                     write(s[0], "after", 5) == 5 && take(s[1], "beforefd", 0, 1, 1, 0, got) &&
                     !close(got[0]) && take(s[1], "after", 0, 1, 0, 0, got);''')
        else:
            special = ('zero byte record carries writer', '''
                ok = give(s[0], "", p + 1, 1) == 0 && take(s[1], "", 0, 1, 1, 0, got) &&
                     write(got[0], "v", 1) == 1 && !close(got[0]) && read_byte(p[0], 'v');''')
        for name, label, body in (*tests, ('recvmsg', *special)):
            yield name, kind + ' ' + label, f'''
                int s[2], p[2], got[3] = {{-1, -1, -1}}; (void)got;
                if (socketpair(AF_UNIX, {kind} | SOCK_NONBLOCK, 0, s) || pipe2(p, O_NONBLOCK)) return 30;
                {body.replace('TYPE', kind)}
                for (int i = 0; i < 2; ++i) {{
                    if (s[i] >= 0 && close(s[i])) return 36;
                    if (p[i] >= 0 && close(p[i])) return 37;
                }}'''


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


if __name__ == '__main__':
    from ndk_children import observe
    from ndk_libc_reference import verify

    observe(lambda: verify(sys.modules[__name__]))
