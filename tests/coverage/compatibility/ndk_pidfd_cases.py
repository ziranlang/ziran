"""Only access the probe's own children and the pipes created for each case."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <poll.h>'
    yield '#include <sys/pidfd.h>'
    yield '#include <sys/wait.h>'
    yield '#include <unistd.h>'
    yield r'''
    static int child_status(pid_t child, int expected) {
        int status = -1;
        if (waitpid(child, &status, 0) != child) abort();
        return WIFEXITED(status) && WEXITSTATUS(status) == expected;
    }
    static int pipe_child(int copy) {
        int gate[2], data[2];
        if (pipe(gate) || pipe(data)) abort();
        pid_t child = fork();
        if (child < 0) abort();
        if (child == 0) {
            char byte;
            close(gate[1]);
            close(data[1]);
            if (read(gate[0], &byte, 1) != 1 || byte != 'g') _exit(41);
            if (copy) {
                int flags = fcntl(data[0], F_GETFL);
                if (flags < 0 || !(flags & O_NONBLOCK) ||
                    read(data[0], &byte, 1) != 1 || byte != 'b') _exit(42);
            }
            _exit(43);
        }
        close(gate[0]);
        close(data[0]);
        int fd = pidfd_open(child, 0);
        if (fd < 0) abort();
        struct pollfd watcher = {fd, POLLIN, 0};
        int ok = fcntl(fd, F_GETFD) == FD_CLOEXEC && poll(&watcher, 1, 0) == 0;
        if (copy) {
            /* Only the child still has the read endpoint. Both descriptors
               must share the queue and the file status flags. */
            int reader = pidfd_getfd(fd, data[0], 0);
            if (reader < 0) abort();
            char byte;
            int flags = fcntl(reader, F_GETFL);
            if (write(data[1], "ab", 2) != 2 || flags < 0 ||
                fcntl(reader, F_SETFL, flags | O_NONBLOCK)) abort();
            ok = ok && fcntl(reader, F_GETFD) == FD_CLOEXEC &&
                 read(reader, &byte, 1) == 1 && byte == 'a';
            if (close(reader)) abort();
        }
        if (close(data[1]) || write(gate[1], "g", 1) != 1 || close(gate[1])) abort();
        siginfo_t info = {0};
        if (waitid(P_PID, child, &info, WEXITED | WNOWAIT)) abort();
        ok = ok && info.si_pid == child && poll(&watcher, 1, 0) == 1 && (watcher.revents & POLLIN);
        int exited = child_status(child, 43);
        if (close(fd)) abort();
        errno = 0;
        return ok && exited && pidfd_open(child, 0) == -1 && errno == ESRCH;
    }
    static int signal_child(void) {
        sigset_t set, saved;
        sigemptyset(&set);
        sigaddset(&set, SIGUSR1);
        /* Block before fork so delivery is deterministic even if the parent
           runs first. Only this child is addressed through the pidfd. */
        if (sigprocmask(SIG_BLOCK, &set, &saved)) abort();
        pid_t parent = getpid();
        pid_t child = fork();
        if (child < 0) abort();
        if (child == 0) {
            siginfo_t info = {0};
            struct timespec timeout = {3, 0};
            int sig = sigtimedwait(&set, &info, &timeout);
            _exit(sig == SIGUSR1 && info.si_signo == SIGUSR1 && info.si_pid == parent ? 51 : 52);
        }
        if (sigprocmask(SIG_SETMASK, &saved, NULL)) abort();
        int fd = pidfd_open(child, 0);
        if (fd < 0) abort();
        int live = pidfd_send_signal(fd, 0, NULL, 0);
        int sent = pidfd_send_signal(fd, SIGUSR1, NULL, 0);
        int exited = child_status(child, 51);
        errno = 0;
        int gone = pidfd_send_signal(fd, 0, NULL, 0) == -1 && errno == ESRCH;
        if (close(fd)) abort();
        return !live && !sent && exited && gone;
    }'''


def checks():
    yield 'pidfd_open', 'close-on-exec, readiness on exit and no handle after reaping', 'ok = pipe_child(0);'
    yield 'pidfd_getfd', 'shared pipe consumption, nonblocking flag and close-on-exec', 'ok = pipe_child(1);'
    yield 'pidfd_send_signal', 'live check, sender identity and stale handle', 'ok = signal_child();'
    for pid in (0, -1):
        yield 'pidfd_open', f'invalid process ID {pid}', f'errno = 0; ok = pidfd_open({pid}, 0) == -1 && errno == EINVAL;'
    yield 'pidfd_open', 'unknown flags', 'errno = 0; ok = pidfd_open(getpid(), 0x80000000u) == -1 && errno == EINVAL;'
    for name, args in [('pidfd_getfd', '-1, 0'), ('pidfd_send_signal', '0, NULL, 0')]:
        yield name, 'invalid descriptor', f'errno = 0; ok = {name}(-1, {args}) == -1 && errno == EBADF;'
    for name, args, label, error in [
        ('pidfd_getfd', '-1, 0', 'invalid source descriptor', 'EBADF'),
        ('pidfd_getfd', '-1, 0x80000000u', 'unknown flags', 'EINVAL'),
        ('pidfd_send_signal', '-1, NULL, 0', 'invalid signal', 'EINVAL'),
        ('pidfd_send_signal', '0, NULL, 0x80000000u', 'unknown flags', 'EINVAL'),
    ]:
        yield name, label, f'''
            int fd = pidfd_open(getpid(), 0);
            if (fd < 0) abort();
            errno = 0;
            ok = {name}(fd, {args}) == -1 && errno == {error};
            if (close(fd)) abort();'''
