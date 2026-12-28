"""Extra Bionic priority checks that require a separate worker thread."""


def declarations():
    yield '''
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
    yield 'nice', 'increment worker only', 'ok = isolated_change(1);'
    yield 'setpriority', 'lower priority by worker TID', 'ok = isolated_change(0);'
