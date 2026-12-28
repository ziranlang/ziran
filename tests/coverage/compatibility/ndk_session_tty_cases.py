"""Attach only fresh slave descriptors and check both ends of the PTY."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <poll.h>'
    yield '#include <pty.h>'
    yield '#include <sys/ioctl.h>'
    yield '#include <termios.h>'
    yield '#include <utmp.h>'
    yield r'''
    static int read_bytes(int fd, const char *bytes, size_t length) {
        for (size_t i = 0; i < length; ++i) {
            struct pollfd watch = {fd, POLLIN, 0};
            char c;
            if (poll(&watch, 1, 2000) != 1 || read(fd, &c, 1) != 1 || c != bytes[i]) return 0;
        }
        return 1;
    }
    static int handoff(void) {
        int gate[2];
        if (pipe(gate)) abort();
        pid_t pid = fork();
        if (pid < 0) abort();
        if (!pid) {
            close(gate[1]);
            _exit(read_bytes(gate[0], "g", 1) && tcgetpgrp(0) == getpid() ? 0 : 1);
        }
        close(gate[0]);
        /* The original group must restore itself from the background. */
        if (signal(SIGTTOU, SIG_IGN) == SIG_ERR || setpgid(pid, pid)) abort();
        int moved = !tcsetpgrp(0, pid) && tcgetpgrp(0) == pid && tcgetsid(0) == getpid();
        if (write(gate[1], "g", 1) != 1 || close(gate[1])) abort();
        int seen = completed(pid);
        return moved && seen && !tcsetpgrp(0, getpgrp()) && tcgetpgrp(0) == getpid();
    }
    static int attached(int job_control) {
        struct winsize size;
        if (getsid(0) != getpid() || getpgrp() != getpid()) return 0;
        for (int fd = 0; fd < 3; ++fd) {
            if (!isatty(fd) || tcgetsid(fd) != getpid() || tcgetpgrp(fd) != getpid() ||
                ioctl(fd, TIOCGWINSZ, &size) || size.ws_row != 33 || size.ws_col != 91) return 0;
        }
        if (job_control && !handoff()) return 0;
        return write(1, "R", 1) == 1 && read_bytes(0, "a\0b", 3) &&
               write(1, "out", 3) == 3 && write(2, "err", 3) == 3;
    }
    static int terminal(int via_forkpty, int job_control) {
        int master, slave;
        struct termios mode;
        struct winsize size = {33, 91, 0, 0};
        if (openpty(&master, &slave, NULL, NULL, &size) || tcgetattr(slave, &mode)) abort();
        cfmakeraw(&mode);
        pid_t pid;
        if (via_forkpty) {
            close(master);
            close(slave);
            pid = forkpty(&master, NULL, &mode, &size);
        } else {
            if (tcsetattr(slave, TCSANOW, &mode)) abort();
            pid = fork();
            if (!pid) {
                close(master);
                if (slave <= 2 || login_tty(slave)) _exit(2);
                errno = 0;
                if (fcntl(slave, F_GETFD) != -1 || errno != EBADF) _exit(3);
            } else close(slave);
        }
        if (pid < 0) abort();
        if (!pid) _exit(attached(job_control) ? 0 : 4);
        int exchanged = read_bytes(master, "R", 1) && write(master, "a\0b", 3) == 3 &&
                        read_bytes(master, "outerr", 6);
        int exited = completed(pid);
        if (close(master)) abort();
        return exchanged && exited;
    }'''


def checks():
    yield 'forkpty', 'raw mode, dimensions, session and three standard streams', 'ok = terminal(1, 0);'
    yield 'login_tty', 'attach slave, duplicate streams and close original', 'ok = terminal(0, 0);'
    yield 'tcsetpgrp', 'transfer foreground to child group and restore', 'ok = terminal(1, 1);'
    yield 'tcsetpgrp', 'invalid descriptor', 'errno = 0; ok = tcsetpgrp(-1, getpid()) == -1 && errno == EBADF;'
    yield 'tcsetpgrp', 'pipe is not a controlling terminal', '''
        int fd[2];
        if (pipe(fd)) abort();
        errno = 0;
        ok = tcsetpgrp(fd[0], getpid()) == -1 && errno == ENOTTY;
        if (close(fd[0]) || close(fd[1])) abort();'''
