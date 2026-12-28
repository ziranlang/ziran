"""Cross-check scheduling writes through independent Bionic readers."""


def declarations():
    yield '#include <pthread.h>'
    yield '#include <sched.h>'
    yield '#include <sys/resource.h>'
    yield '#include <unistd.h>'
    yield '''
    static int matches(int policy) {
        struct sched_param kernel = {-1}, thread = {-1};
        int observed = -1;
        return sched_getscheduler(0) == policy && !sched_getparam(gettid(), &kernel) &&
               !pthread_getschedparam(pthread_self(), &observed, &thread) &&
               observed == policy && kernel.sched_priority == 0 && thread.sched_priority == 0;
    }
    static int priority(void) {
        errno = 0;
        int value = getpriority(PRIO_PROCESS, 0);
        if (errno || value < -20 || value > 19) abort();
        return value;
    }
    /* Increases to the nice value need not be reversible. End the worker
       after each one, then verify the creator's priority did not change. */
    struct change { int initial, use_nice, passed; };
    static void *lower(void *arg) {
        struct change *c = arg;
        int target = c->initial + 1;
        if (priority() != c->initial || getpid() == gettid()) return NULL;
        errno = 0;
        if (c->use_nice) {
            if (nice(1) != target || errno) return NULL;
        } else if (setpriority(PRIO_PROCESS, gettid(), target)) return NULL;
        c->passed = priority() == target && getpriority(PRIO_PROCESS, getpid()) == c->initial;
        return arg;
    }
    static int isolated_change(int use_nice) {
        struct change c = {priority(), use_nice, 0};
        if (c.initial == 19) {
            fputs("Need an initial nice value below 19\\n", stderr);
            abort();
        }
        pthread_t worker;
        void *result = NULL;
        if (pthread_create(&worker, NULL, lower, &c) || pthread_join(worker, &result)) abort();
        return result == &c && c.passed && priority() == c.initial;
    }'''


def checks():
    for name, call in [('sched_setscheduler', 'sched_setscheduler(0, policy, &p)'),
                       ('pthread_setschedparam', 'pthread_setschedparam(pthread_self(), policy, &p)')]:
        yield name, 'change normal policy and restore it', f'''
            int before = sched_getscheduler(0);
            if (before != SCHED_OTHER && before != SCHED_BATCH) abort();
            int policy = before == SCHED_OTHER ? SCHED_BATCH : SCHED_OTHER;
            struct sched_param p = {{0}};
            ok = !{call} && matches(policy);
            policy = before;
            if ({call} || !matches(before)) abort();'''
        for label, policy, priority in [('unknown policy', '9999', 0), ('nonzero normal priority', 'SCHED_OTHER', 1)]:
            failure = f'{call} == EINVAL' if name.startswith('pthread') else f'{call} == -1 && errno == EINVAL'
            yield name, label + ' preserves scheduler', f'''
                int before = sched_getscheduler(0), policy = {policy};
                struct sched_param p = {{{priority}}};
                errno = 0;
                ok = {failure} && matches(before);'''
    for name, call in [('sched_setparam', 'sched_setparam(gettid(), &p)'),
                       ('pthread_setschedprio', 'pthread_setschedprio(pthread_self(), p.sched_priority)')]:
        for priority in [0, -1, 1]:
            expected = f'{call} == 0'
            if priority:
                expected = f'{call} == EINVAL' if name.startswith('pthread') else f'{call} == -1 && errno == EINVAL'
            yield name, f'priority {priority} preserves normal policy', f'''
                int before = sched_getscheduler(0);
                struct sched_param p = {{{priority}}};
                errno = 0;
                ok = {expected} && matches(before);'''
    yield 'sched_setaffinity', 'restrict to a permitted CPU then restore the exact mask', '''
        cpu_set_t before, one, after;
        if (sched_getaffinity(0, sizeof before, &before)) abort();
        int cpu = sched_getcpu();
        if (cpu < 0 || cpu >= CPU_SETSIZE || !CPU_ISSET(cpu, &before)) abort();
        CPU_ZERO(&one);
        CPU_SET(cpu, &one);
        ok = !sched_setaffinity(gettid(), sizeof one, &one) && sched_getcpu() == cpu &&
             !sched_getaffinity(0, sizeof after, &after) && CPU_EQUAL(&one, &after);
        if (sched_setaffinity(0, sizeof before, &before) ||
            sched_getaffinity(0, sizeof after, &after) || !CPU_EQUAL(&before, &after)) abort();'''
    yield 'sched_setaffinity', 'empty mask leaves affinity unchanged', '''
        cpu_set_t before, empty, after;
        CPU_ZERO(&empty);
        if (sched_getaffinity(0, sizeof before, &before)) abort();
        errno = 0;
        ok = sched_setaffinity(0, sizeof empty, &empty) == -1 && errno == EINVAL &&
             !sched_getaffinity(0, sizeof after, &after) && CPU_EQUAL(&before, &after);'''
    yield 'nice', 'increment worker only', 'ok = isolated_change(1);'
    yield 'nice', 'read current value with zero increment', '''
        int before = priority();
        errno = 0;
        ok = nice(0) == before && errno == 0 && priority() == before;'''
    yield 'setpriority', 'lower priority by worker TID', 'ok = isolated_change(0);'
    yield 'setpriority', 'unknown selector leaves priority unchanged', '''
        int before = priority();
        errno = 0;
        ok = setpriority(99, 0, 19) == -1 && errno == EINVAL && priority() == before;'''
