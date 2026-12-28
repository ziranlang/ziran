"""Observe descriptor flags, queued bytes and window dimensions through ioctl."""


def declarations():
    for header in ('sys/ioctl.h', 'fcntl.h', 'unistd.h', 'sys/socket.h', 'sys/inotify.h', 'sys/stat.h', 'termios.h'):
        yield f'#include <{header}>'
    yield '''static int pending_bytes(int fd, int expected) {
        int output[3] = {123, -100, 321};
        errno = EDOM;
        return !ioctl(fd, FIONREAD, output + 1) && errno == EDOM &&
               output[0] == 123 && output[1] == expected && output[2] == 321;
    }'''


def checks():
    pipe = 'int p[2]; if (pipe(p)) return 10; '
    cleanup = ' if (close(p[0]) || close(p[1])) return 11;'
    for op in ('FIOCLEX', 'FIONCLEX', 'FIONBIO', 'TIOCGWINSZ', 'TIOCSWINSZ', 'FIONREAD', '0x78ff'):
        yield 'ioctl', op + ' invalid descriptor', f'''
            int out[2] = {{12, 14}}; errno = 0;
            ok = ioctl(-1, {op}, out) == -1 && errno == EBADF && out[0] == 12 && out[1] == 14;'''
    for op in ('FIOCLEX', 'FIONCLEX'):
        start, end = ('0', 'FD_CLOEXEC') if op == 'FIOCLEX' else ('FD_CLOEXEC', '0')
        yield 'ioctl', op + ' is idempotent and local to one descriptor', pipe + f'''
            int alias = dup(p[0]);
            if (alias < 0 || fcntl(alias, F_SETFD, {start})) return 12;
            errno = EDOM;
            ok = !ioctl(alias, {op}) && errno == EDOM && !ioctl(alias, {op}) &&
                 fcntl(alias, F_GETFD) == {end} && !fcntl(p[0], F_GETFD) && !fcntl(p[1], F_GETFD);
            if (close(alias)) return 13;''' + cleanup
    for value in (0, 1, -1, 42):
        yield 'ioctl', f'FIONBIO {value} updates shared flags only', pipe + f'''
            int alias = dup(p[0]), value = {value};
            int before = O_APPEND | (value ? 0 : O_NONBLOCK);
            if (alias < 0 || fcntl(alias, F_SETFL, before) || fcntl(alias, F_SETFD, FD_CLOEXEC)) return 14;
            int flags = fcntl(alias, F_GETFL);
            int expected = (flags & ~O_NONBLOCK) | (value ? O_NONBLOCK : 0);
            errno = EDOM;
            ok = !ioctl(alias, FIONBIO, &value) && errno == EDOM && value == {value} &&
                 fcntl(alias, F_GETFL) == expected && fcntl(p[0], F_GETFL) == expected &&
                 fcntl(alias, F_GETFD) == FD_CLOEXEC && !(fcntl(p[1], F_GETFL) & O_NONBLOCK);
            if (close(alias)) return 15;''' + cleanup
    yield 'ioctl', 'nonblocking read from an empty pipe', pipe + '''
        int one = 1; char byte = '!';
        ok = !ioctl(p[0], FIONBIO, &one) && read(p[0], &byte, 1) == -1 && errno == EAGAIN && byte == '!';''' + cleanup
    for op, error in [('FIONBIO', 'EFAULT'), ('FIONREAD', 'EFAULT'), ('TIOCGWINSZ', 'ENOTTY'),
                      ('TIOCSWINSZ', 'ENOTTY'), ('0x78ff', 'ENOTTY')]:
        yield 'ioctl', op + ' null argument on pipe', pipe + f'''
            int before = fcntl(p[0], F_GETFL); errno = 0;
            ok = ioctl(p[0], {op}, (void *)0) == -1 && errno == {error} &&
                 fcntl(p[0], F_GETFL) == before;''' + cleanup
    yield 'ioctl', 'both pipe ends see partial reads without consuming the queue', pipe + '''
        char buf[7] = {0};
        ok = pending_bytes(p[0], 0) && write(p[1], "abcdef", 6) == 6 && pending_bytes(p[1], 6) &&
             pending_bytes(p[0], 6) && read(p[0], buf, 2) == 2 && pending_bytes(p[1], 4) &&
             read(p[0], buf+2, 4) == 4 && !strcmp(buf, "abcdef") && pending_bytes(p[0], 0);''' + cleanup
    for offset in (0, 3, 6, 10):
        yield 'ioctl', f'regular file at offset {offset} survives unlink', f'''
            int fd = open("sample", O_CREAT|O_EXCL|O_RDWR, 0600);
            if (fd < 0 || unlink("sample") || write(fd, "abcdef", 6) != 6) return 16;
            ok = lseek(fd, {offset}, SEEK_SET) == {offset} && pending_bytes(fd, {6-offset}) &&
                 lseek(fd, 0, SEEK_CUR) == {offset};
            if (close(fd)) return 17;'''
    for kind in ('SOCK_STREAM', 'SOCK_DGRAM', 'SOCK_SEQPACKET'):
        stream = kind == 'SOCK_STREAM'
        yield 'ioctl', kind + ' queue across two sends and a short read', f'''
            int p[2]; char buf[8] = {{0}};
            if (socketpair(AF_UNIX, {kind}|SOCK_NONBLOCK, 0, p)) return 18;
            ok = pending_bytes(p[1], 0) && write(p[0], "abc", 3) == 3 && write(p[0], "defg", 4) == 4 &&
                 pending_bytes(p[1], {3 if kind == 'SOCK_DGRAM' else 7}) && read(p[1], buf, 2) == 2 &&
                 !memcmp(buf, "ab", 2) && pending_bytes(p[1], {5 if stream else 4}) &&
                 read(p[1], buf, 8) == {5 if stream else 4} && pending_bytes(p[1], 0);''' + cleanup
    yield 'ioctl', 'empty datagram is distinct from the next packet', '''
        int p[2]; char buf[4];
        if (socketpair(AF_UNIX, SOCK_DGRAM|SOCK_NONBLOCK, 0, p)) return 19;
        ok = send(p[0], "", 0, 0) == 0 && send(p[0], "abc", 3, 0) == 3 && pending_bytes(p[1], 0) &&
             recv(p[1], buf, sizeof buf, 0) == 0 && pending_bytes(p[1], 3);''' + cleanup
    for op in ('TIOCGWINSZ', 'TIOCSWINSZ'):
        yield 'ioctl', op + ' master and alias share every field', f'''
            int fd = posix_openpt(O_RDWR | O_NOCTTY), alias = dup(fd);
            struct winsize size = {{31, 102, 643, 407}}, got = {{0}};
            if (fd < 0 || alias < 0) return 23;
            ok = !{'ioctl(fd, TIOCSWINSZ, &size)' if op == 'TIOCSWINSZ' else 'tcsetwinsize(fd, &size)'} &&
                 !{'ioctl(alias, TIOCGWINSZ, &got)' if op == 'TIOCGWINSZ' else 'tcgetwinsize(alias, &got)'} &&
                 got.ws_row == 31 && got.ws_col == 102 && got.ws_xpixel == 643 && got.ws_ypixel == 407;
            if (close(alias) || close(fd)) return 24;'''
    yield 'ioctl', 'inotify counts padded records until read', '''
        int fd = inotify_init1(IN_NONBLOCK);
        if (fd < 0) { perror("inotify_init1"); return 20; }
        if (mkdir("watched", 0700) || inotify_add_watch(fd, "watched", IN_CREATE|IN_DELETE) < 0) return 25;
        int f = open("watched/event", O_CREAT|O_EXCL|O_WRONLY, 0600);
        if (f < 0 || close(f) || unlink("watched/event")) return 21;
        char buf[128]; int bytes = 2 * (sizeof(struct inotify_event) + 16);
        ok = pending_bytes(fd, bytes) && read(fd, buf, sizeof buf) == bytes && pending_bytes(fd, 0);
        if (close(fd) || rmdir("watched")) return 22;'''
