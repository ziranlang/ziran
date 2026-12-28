"""Create groups inside the probe and address only the groups it owns."""


def declarations():
    yield '#include <signal.h>'
    yield '#include <sys/wait.h>'
    yield '#include <unistd.h>'
    yield '''
    static int completed(pid_t child) {
        int status;
        if (child <= 1 || waitpid(child, &status, 0) != child) abort();
        return WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }
    static pid_t group_member(const sigset_t *signals, pid_t parent, pid_t group) {
        pid_t pid = fork();
        if (pid < 0) abort();
        if (pid == 0) {
            siginfo_t info = {0};
            struct timespec limit = {3, 0};
            int received = sigtimedwait(signals, &info, &limit);
            _exit(received == SIGUSR1 && info.si_pid == parent &&
                  getpgrp() == (group ? group : getpid()) && getsid(0) == parent ? 0 : 1);
        }
        return pid;
    }
    static int signal_group(void) {
        pid_t me = getpid();
        if (setsid() != me) return 0;
        sigset_t set;
        sigemptyset(&set);
        sigaddset(&set, SIGUSR1);
        if (sigprocmask(SIG_BLOCK, &set, NULL)) abort();
        pid_t leader = group_member(&set, me, 0);
        if (leader <= 1 || setpgid(leader, 0) || getpgid(leader) != leader) abort();
        pid_t other = group_member(&set, me, leader);
        if (setpgid(other, leader) || getpgid(other) != leader || getpgrp() == leader) abort();
        int exists = killpg(leader, 0) == 0;
        int sent = killpg(leader, SIGUSR1) == 0;
        int first = completed(leader);
        int second = completed(other);
        sigset_t pending;
        if (sigpending(&pending)) abort();
        errno = 0;
        int gone = killpg(leader, 0) == -1 && errno == ESRCH;
        return exists && sent && first && second && gone && !sigismember(&pending, SIGUSR1);
    }'''


def child(body):
    return '''
        pid_t child = fork();
        if (!child) {
            pid_t me = getpid();
            int result = 0;
            ''' + body + '''
            _exit(result ? 0 : 1);
        }
        ok = completed(child);'''


def checks():
    yield 'setsid', 'new session and group with the child as leader', child('''
        result = getsid(0) != me && setsid() == me && getsid(0) == me &&
                 getsid(me) == me && getpgrp() == me && getpgid(me) == me;''')
    yield 'setsid', 'session leader cannot create another session', child('''
        if (setsid() != me) _exit(2);
        errno = 0;
        result = setsid() == -1 && errno == EPERM && getsid(0) == me;''')
    yield 'setsid', 'existing group leader cannot start a session', child('''
        if (setpgid(0, 0)) _exit(2);
        errno = 0;
        result = setsid() == -1 && errno == EPERM && getpgrp() == me;''')
    for name, call in [('setpgid', 'setpgid(0, 0)'), ('setpgrp', 'setpgrp()')]:
        yield name, 'create group without changing session', child(f'''
            pid_t session = getsid(0);
            result = getpgrp() != me && !{call} && getpgrp() == me &&
                     getpgid(me) == me && getsid(0) == session && !{call};''')
        yield name, 'reject a session leader', child(f'''
            if (setsid() != me) _exit(2);
            errno = 0;
            result = {call} == -1 && errno == EPERM && getpgid(0) == me;''')
    yield 'setpgid', 'negative group leaves membership unchanged', child('''
        pid_t group = getpgrp();
        errno = 0;
        result = setpgid(me, -1) == -1 && errno == EINVAL && getpgrp() == group;''')
    yield 'setpgid', 'reaped child no longer addressable', '''
        pid_t pid = fork();
        if (!pid) _exit(0);
        if (!completed(pid)) abort();
        errno = 0;
        ok = setpgid(pid, pid) == -1 && errno == ESRCH;'''
    yield 'killpg', 'deliver to two group members only, then reject the empty group', child('''
        result = me > 1 && signal_group();''')
