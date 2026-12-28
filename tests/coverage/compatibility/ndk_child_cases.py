"""Test fork handlers, address space separation and exact child status."""


def declarations():
    yield '#include <pthread.h>'
    yield '#include <sys/wait.h>'
    yield '#include <unistd.h>'
    yield r'''
    static int reaped(pid_t pid, int code) {
        int status = -1;
        if (pid <= 0 || waitpid(pid, &status, 0) != pid) abort();
        return WIFEXITED(status) && WEXITSTATUS(status) == code;
    }
    static pid_t exiting(int code) {
        pid_t pid = fork();
        if (pid == 0) _exit(code);
        if (pid < 0) abort();
        return pid;
    }
    static volatile unsigned trace;
    static void before_a(void) { trace = trace * 10 + 1; }
    static void before_b(void) { trace = trace * 10 + 2; }
    static void parent_a(void) { trace = trace * 10 + 3; }
    static void parent_b(void) { trace = trace * 10 + 4; }
    static void child_a(void) { trace = trace * 10 + 5; }
    static void child_b(void) { trace = trace * 10 + 6; }
    static int handlers(int skip) {
        trace = 0;
        pid_t pid = skip ? _Fork() : fork();
        if (pid == 0) _exit(trace == (skip ? 0 : 2156) ? 73 : 74);
        int ok = reaped(pid, 73) && trace == (skip ? 0 : 2134);
        trace = 0;
        return ok;
    }
    static int suspended_parent(void) {
        trace = 0;
        pid_t pid = vfork();
        if (pid == 0) _exit(61);
        return reaped(pid, 61) && trace == 0;
    }'''


def checks():
    yield 'fork', 'child identity and private write', '''
        pid_t parent = getpid();
        volatile int marker = 27;
        pid_t pid = fork();
        if (pid == 0) {
            marker = 51;
            _exit(getppid() == parent && getpid() != parent && marker == 51 ? 21 : 22);
        }
        ok = reaped(pid, 21) && marker == 27;'''
    yield 'wait', 'any child and low eight exit bits', '''
        int status = -1;
        pid_t pid = exiting(0x1a7);
        ok = wait(&status) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0xa7;'''
    yield 'wait', 'empty child set', 'errno = 0; ok = wait(NULL) == -1 && errno == ECHILD;'
    yield 'waitpid', 'select the second of two children first', '''
        pid_t first = exiting(33), second = exiting(44);
        int second_ok = reaped(second, 44);
        ok = reaped(first, 33) && second_ok && first != second;'''
    yield 'waitpid', 'no hang before release, then consume exactly once', '''
        int gate[2];
        if (pipe(gate)) abort();
        pid_t pid = fork();
        if (pid == 0) {
            char byte;
            close(gate[1]);
            _exit(read(gate[0], &byte, 1) == 1 && byte == 'x' ? 17 : 18);
        }
        if (pid < 0) abort();
        close(gate[0]);
        int pending = waitpid(pid, NULL, WNOHANG) == 0;
        if (write(gate[1], "x", 1) != 1 || close(gate[1])) abort();
        ok = reaped(pid, 17) && pending && waitpid(pid, NULL, 0) == -1 && errno == ECHILD;'''
    yield 'wait4', 'exit status and populated resource accounting', '''
        struct rusage usage;
        memset(&usage, 0xff, sizeof usage);
        int status = -1;
        pid_t pid = exiting(109);
        ok = wait4(pid, &status, 0, &usage) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 109 &&
             usage.ru_utime.tv_sec >= 0 && usage.ru_stime.tv_sec >= 0 && usage.ru_minflt >= 0;'''
    yield 'wait4', 'no more children', 'errno = 0; ok = wait4(-1, NULL, WNOHANG, NULL) == -1 && errno == ECHILD;'
    yield 'waitid', 'observe without consuming and then reap by pid', '''
        siginfo_t info = {0};
        pid_t pid = exiting(47);
        int seen = !waitid(P_PID, pid, &info, WEXITED | WNOWAIT) && info.si_pid == pid &&
                   info.si_signo == SIGCHLD && info.si_code == CLD_EXITED && info.si_status == 47;
        ok = reaped(pid, 47) && seen;'''
    yield 'waitid', 'consume any exited child and reject second wait', '''
        siginfo_t info = {0};
        pid_t pid = exiting(255);
        ok = !waitid(P_ALL, 0, &info, WEXITED) && info.si_pid == pid && info.si_status == 255 &&
             info.si_code == CLD_EXITED && waitid(P_PID, pid, &info, WEXITED) == -1 && errno == ECHILD;'''
    yield 'pthread_atfork', 'reverse preparation and ordered parent and child callbacks', '''
        if (pthread_atfork(before_a, parent_a, child_a) || pthread_atfork(before_b, parent_b, child_b)) abort();
        ok = handlers(0);'''
    yield '_Fork', 'registered callbacks skipped in both processes', 'ok = handlers(1);'
    yield 'vfork', 'immediate child exit with parent callbacks skipped', 'ok = suspended_parent();'
