"""Check physical stack addresses, active stack protection and pause interruption."""


def declarations():
    yield '#include <signal.h>'
    yield '#include <stdint.h>'
    yield '#include <sys/time.h>'
    yield '#include <unistd.h>'
    yield '''
    static volatile sig_atomic_t delivery;
    static void inspect_stack(int signo) {
        int saved = errno;
        volatile unsigned char local;
        stack_t current, off = {.ss_flags = SS_DISABLE};
        if (!sigaltstack(NULL, &current)) {
            uintptr_t here = (uintptr_t)&local, base = (uintptr_t)current.ss_sp;
            int inside = here >= base && here - base < current.ss_size;
            if (!inside && !current.ss_flags) delivery = 1;
            if (!inside && current.ss_flags == SS_DISABLE) delivery = 2;
            if (inside && current.ss_flags == SS_ONSTACK &&
                sigaltstack(&off, NULL) == -1 && errno == EPERM) delivery = 3;
        }
        errno = saved;
    }
    static int configured(const stack_t *wanted) {
        stack_t state;
        return !sigaltstack(NULL, &state) && state.ss_flags == wanted->ss_flags &&
               ((state.ss_flags & SS_DISABLE) ||
                (state.ss_sp == wanted->ss_sp && state.ss_size == wanted->ss_size));
    }
    static int stack_case(int flags, int scenario, int expected) {
        stack_t old, next = {0}, off = {.ss_flags = SS_DISABLE};
        next.ss_size = 128 * 1024;
        next.ss_sp = malloc(next.ss_size);
        if (!next.ss_sp || sigaltstack(&next, &old)) abort();
        int ok = configured(&next);
        if (scenario == 1 || scenario == 2) {
            stack_t invalid = next;
            if (scenario == 1) invalid.ss_size = 1;
            else invalid.ss_flags = 0x100;
            errno = 0;
            ok = ok && sigaltstack(&invalid, NULL) == -1 && errno == expected && configured(&next);
        } else {
            struct sigaction sa = {0}, prior;
            sigset_t set, mask;
            sigemptyset(&set);
            sigaddset(&set, SIGUSR1);
            sigemptyset(&sa.sa_mask);
            sa.sa_handler = inspect_stack;
            sa.sa_flags = flags;
            if (scenario == 3 && sigaltstack(&off, NULL)) abort();
            if (sigaction(SIGUSR1, &sa, &prior) || sigprocmask(SIG_UNBLOCK, &set, &mask)) abort();
            delivery = 0;
            ok = ok && !raise(SIGUSR1) && delivery == expected && configured(scenario == 3 ? &off : &next);
            if (sigprocmask(SIG_SETMASK, &mask, NULL) || sigaction(SIGUSR1, &prior, NULL)) abort();
        }
        if (sigaltstack(&old, NULL) || !configured(&old)) abort();
        free(next.ss_sp);
        return ok;
    }
    static void alarm_handler(int signo) { delivery = signo; }
    static int interrupted(int flags) {
        struct sigaction sa = {0}, old;
        sigset_t set, mask;
        sigemptyset(&set);
        sigaddset(&set, SIGALRM);
        sigemptyset(&sa.sa_mask);
        sa.sa_handler = alarm_handler;
        sa.sa_flags = flags;
        if (sigaction(SIGALRM, &sa, &old) || sigprocmask(SIG_UNBLOCK, &set, &mask)) abort();
        /* A periodic alarm also covers preemption between arming and pause. */
        struct itimerval timer = {{0, 5000}, {0, 5000}}, off = {0};
        delivery = 0;
        if (setitimer(ITIMER_REAL, &timer, NULL)) abort();
        errno = 0;
        int ok = pause() == -1 && errno == EINTR && delivery == SIGALRM;
        /* Drop a pending tick before restoring the original disposition. */
        sa.sa_handler = SIG_IGN;
        if (sigprocmask(SIG_BLOCK, &set, NULL) || setitimer(ITIMER_REAL, &off, NULL) ||
            sigaction(SIGALRM, &sa, NULL) || sigaction(SIGALRM, &old, NULL) ||
            sigprocmask(SIG_SETMASK, &mask, NULL)) abort();
        return ok;
    }'''


def checks():
    yield 'sigaltstack', 'reject too little space without replacing stack', 'ok = stack_case(0, 1, ENOMEM);'
    yield 'sigaltstack', 'reject unknown flags without replacing stack', 'ok = stack_case(0, 2, EINVAL);'
    yield 'sigaltstack', 'ordinary handler outside configured stack', 'ok = stack_case(0, 0, 1);'
    yield 'sigaltstack', 'disabled stack with SA_ONSTACK', 'ok = stack_case(SA_ONSTACK, 3, 2);'
    yield 'sigaltstack', 'active stack contains handler and rejects disable', 'ok = stack_case(SA_ONSTACK, 0, 3);'
    for flags in ['0', 'SA_RESTART']:
        yield 'pause', 'interrupt with SIGALRM and flags ' + flags, f'ok = interrupted({flags});'
