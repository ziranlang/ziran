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
    }'''


def checks():
    for name, call in [('sched_setscheduler', 'sched_setscheduler(0, policy, &p)'),
                       ('pthread_setschedparam', 'pthread_setschedparam(pthread_self(), policy, &p)')]:
        yield name, 'change normal policy and restore it', f'''
            int before = sched_getscheduler(0);
            if (before != SCHED_OTHER && before != SCHED_BATCH) abort();
            int policy = before == SCHED_OTHER ? SCHED_BATCH : SCHED_OTHER;
            struct sched_param p = {{0}};
            errno = 57;
            ok = !{call} && errno == 57 && matches(policy);
            policy = before;
            if ({call} || !matches(before)) abort();'''
        for label, policy, priority in [('unknown policy', '9999', 0), ('nonzero normal priority', 'SCHED_OTHER', 1)]:
            failure = f'{call} == EINVAL && errno == 0' if name.startswith('pthread') else f'{call} == -1 && errno == EINVAL'
            yield name, label + ' preserves scheduler', f'''
                int before = sched_getscheduler(0), policy = {policy};
                struct sched_param p = {{{priority}}};
                errno = 0;
                ok = {failure} && matches(before);'''
    for name, call in [('sched_setparam', 'sched_setparam(gettid(), &p)'),
                       ('pthread_setschedprio', 'pthread_setschedprio(pthread_self(), p.sched_priority)')]:
        for priority in [0, -1, 1]:
            expected = f'{call} == 0 && errno == 0'
            if priority:
                expected = f'{call} == EINVAL && errno == 0' if name.startswith('pthread') else f'{call} == -1 && errno == EINVAL'
            yield name, f'priority {priority} preserves normal policy', f'''
                int before = sched_getscheduler(0);
                struct sched_param p = {{{priority}}};
                errno = 0;
                ok = {expected} && matches(before);'''
    yield 'sched_setaffinity', 'restrict to a permitted CPU then restore the exact mask', '''
        cpu_set_t before, one, after;
        if (sched_getaffinity(0, sizeof before, &before)) abort();
        if (CPU_COUNT(&before) < 2) {
            fputs("Need two permitted CPUs to observe affinity changes\\n", stderr);
            abort();
        }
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
    yield 'nice', 'read current value with zero increment', '''
        int before = priority();
        errno = 0;
        ok = nice(0) == before && errno == 0 && priority() == before;'''
    yield 'setpriority', 'unknown selector leaves priority unchanged', '''
        int before = priority();
        errno = 0;
        ok = setpriority(99, 0, 19) == -1 && errno == EINVAL && priority() == before;'''
    for name, call in [('sched_setscheduler', 'sched_setscheduler(100000000, SCHED_OTHER, &p)'),
                       ('sched_setparam', 'sched_setparam(100000000, &p)')]:
        yield name, 'nonexistent task leaves caller unchanged', f'''
            struct sched_param p = {{0}};
            int before = sched_getscheduler(0);
            errno = 0;
            ok = {call} == -1 && errno == ESRCH && matches(before);'''
    yield 'sched_setaffinity', 'zero length leaves affinity unchanged', '''
        cpu_set_t before, after;
        if (sched_getaffinity(0, sizeof before, &before)) abort();
        errno = 0;
        ok = sched_setaffinity(0, 0, &before) == -1 && errno == EINVAL &&
             !sched_getaffinity(0, sizeof after, &after) && CPU_EQUAL(&before, &after);'''
    yield 'setpriority', 'missing process does not change caller priority', '''
        int before = priority();
        errno = 0;
        ok = setpriority(PRIO_PROCESS, 100000000, before) == -1 && errno == ESRCH && priority() == before;'''
    # Each measurement launches a new process. Lower only its own priority.
    yield 'nice', 'increase nice value and check the caller TID', '''
        int before = priority();
        if (before > 17) {
            fputs("Need an initial nice value at most 17\\n", stderr);
            abort();
        }
        errno = 0;
        ok = nice(1) == before + 1 && !errno && priority() == before + 1 &&
             getpriority(PRIO_PROCESS, gettid()) == before + 1;'''
    yield 'setpriority', 'lower calling thread priority and cross-check via nice', '''
        int before = priority();
        if (before >= 19) abort();
        errno = 0;
        ok = !setpriority(PRIO_PROCESS, gettid(), before + 1) && !errno &&
             priority() == before + 1 && nice(0) == before + 1;'''
