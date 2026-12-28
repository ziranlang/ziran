"""Check child status, observation without reaping and raw wait resource output."""

import ndk_child_cases


def declarations():
    yield from ndk_child_cases.declarations()
    yield '#include <sys/resource.h>'
    yield '''#ifdef __ANDROID__
    void __exit(int);
    int __waitid(int, pid_t, siginfo_t *, int, void *);
    #endif
    static void unexpected_cleanup(void) { _exit(83); }'''


def checks():
    for code in (0, 1, 127, 255, 256, 0x1a7, -2):
        yield '__exit', f'no atexit cleanup, status {code}', f'''
            pid_t pid = fork();
            if (pid == 0) {{
                if (atexit(unexpected_cleanup)) _exit(84);
                __exit({code});
                _exit(85);
            }}
            ok = reaped(pid, {code & 255});'''
    for mode, selector in [('P_PID', 'pid'), ('P_ALL', '0')]:
        for code in (0, 41, 0x1ff):
            yield '__waitid', f'{mode} inspect and reap status {code}', f'''
                pid_t pid = exiting({code});
                siginfo_t seen = {{0}}, taken = {{0}};
                struct rusage usage;
                memset(&usage, 0xff, sizeof usage);
                errno = EDOM;
                int observed = !__waitid({mode}, {selector}, &seen, WEXITED | WNOWAIT, &usage) &&
                    errno == EDOM && seen.si_signo == SIGCHLD && seen.si_code == CLD_EXITED &&
                    seen.si_pid == pid && seen.si_uid == getuid() && seen.si_status == {code & 255} &&
                    usage.ru_utime.tv_sec >= 0 && usage.ru_stime.tv_sec >= 0 && usage.ru_minflt >= 0;
                if (__waitid(P_PID, pid, &taken, WEXITED, NULL)) abort();
                ok = observed && taken.si_pid == pid && taken.si_code == CLD_EXITED &&
                    taken.si_status == seen.si_status && waitpid(pid, NULL, WNOHANG) == -1 && errno == ECHILD;'''
    for mode, pid, flags, error in [('P_ALL', '0', 'WEXITED | WNOHANG', 'ECHILD'),
                                    ('P_PID', '0', 'WEXITED', 'EINVAL'),
                                    ('P_ALL', '0', 'WNOHANG', 'EINVAL'),
                                    ('-1', '0', 'WEXITED', 'EINVAL')]:
        yield '__waitid', f'reject {mode} {pid} {flags}', f'''
            siginfo_t info = {{0}};
            errno = EDOM;
            ok = __waitid({mode}, {pid}, &info, {flags}, NULL) == -1 && errno == {error};'''
