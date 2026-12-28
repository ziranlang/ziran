"""Worker identity, condition handoffs, return values and thread exit."""


def declarations():
    yield '#include <pthread.h>'
    yield '#include <stdint.h>'
    yield '#include <threads.h>'
    yield '#include <unistd.h>'
    yield r'''
    struct job {
        int c11, explicit_exit, detached, value, rounds;
        int step, observed, cleaned, destroyed, parent_tid;
        pthread_t parent, child;
        pthread_key_t key;
        pthread_mutex_t lock;
        pthread_cond_t ready;
        mtx_t mutex;
        cnd_t condition;
    };

    static void acquire(struct job *j) {
        if (j->c11 ? mtx_lock(&j->mutex) != thrd_success : pthread_mutex_lock(&j->lock)) abort();
    }
    static void release(struct job *j) {
        if (j->c11 ? mtx_unlock(&j->mutex) != thrd_success : pthread_mutex_unlock(&j->lock)) abort();
    }
    static void wait_for_step(struct job *j, int step) {
        while (j->step < step) {
            if (j->c11 ? cnd_wait(&j->condition, &j->mutex) != thrd_success :
                         pthread_cond_wait(&j->ready, &j->lock)) abort();
        }
    }
    static void advance(struct job *j) {
        ++j->step;
        if (j->c11 ? cnd_signal(&j->condition) != thrd_success : pthread_cond_signal(&j->ready)) abort();
    }
    static int attributes(pthread_t thread, int expected) {
        pthread_attr_t attr;
        int state = -1;
        void *base = NULL;
        size_t size = 0;
        if (pthread_getattr_np(thread, &attr)) return 0;
        int ok = !pthread_attr_getdetachstate(&attr, &state) && state == expected &&
                 !pthread_attr_getstack(&attr, &base, &size) && base && size >= PTHREAD_STACK_MIN;
        if (pthread_equal(thread, pthread_self())) {
            uintptr_t local = (uintptr_t)&state, start = (uintptr_t)base;
            ok = ok && local >= start && local - start < size;
        }
        return !pthread_attr_destroy(&attr) && ok;
    }
    static void cleanup(void *arg) {
        struct job *j = arg;
        j->cleaned++;
    }
    /* The last handoff comes from the key destructor. A detached worker
       never touches the job after this unlock. */
    static void finished(void *arg) {
        struct job *j = arg;
        acquire(j);
        if (j->cleaned != j->explicit_exit) abort();
        j->destroyed++;
        advance(j);
        release(j);
    }
    static void exchange(struct job *j) {
        acquire(j);
        if (pthread_getspecific(j->key) || pthread_setspecific(j->key, j) ||
            pthread_getspecific(j->key) != j) abort();
        j->observed = pthread_equal(j->child, pthread_self()) &&
                      !pthread_equal(j->parent, pthread_self()) &&
                      j->parent_tid != gettid() && pthread_gettid_np(j->child) == gettid() &&
                      (!j->c11 || thrd_equal(thrd_current(), j->child)) &&
                      attributes(j->child, j->detached ? PTHREAD_CREATE_DETACHED : PTHREAD_CREATE_JOINABLE);
        for (int i = 0; i < j->rounds; i++) {
            advance(j);
            wait_for_step(j, 2 * i + 2);
            if (j->step != 2 * i + 2) abort();
        }
        release(j);
    }
    static void *posix_worker(void *arg) {
        struct job *j = arg;
        exchange(j);
        void *answer = j->value ? &j->value : NULL;
        pthread_cleanup_push(cleanup, j);
        if (j->explicit_exit) {
            pthread_exit(answer);
            abort();
        }
        pthread_cleanup_pop(0);
        return answer;
    }
    static int c11_worker(void *arg) {
        struct job *j = arg;
        exchange(j);
        pthread_cleanup_push(cleanup, j);
        if (j->explicit_exit) {
            thrd_exit(j->value);
            abort();
        }
        pthread_cleanup_pop(0);
        return j->value;
    }
    static int exercise(int c11, int explicit_exit, int detached, int value, int rounds) {
        struct job j = {0};
        j.c11 = c11;
        j.explicit_exit = explicit_exit;
        j.detached = detached;
        j.value = value;
        j.rounds = rounds;
        j.parent = pthread_self();
        j.parent_tid = gettid();
        if (pthread_key_create(&j.key, finished) || pthread_setspecific(j.key, &value)) abort();
        if (c11) {
            if (mtx_init(&j.mutex, mtx_plain) != thrd_success || cnd_init(&j.condition) != thrd_success) abort();
        } else if (pthread_mutex_init(&j.lock, NULL) || pthread_cond_init(&j.ready, NULL)) abort();
        /* Hold the mutex until the child handle and detach state are published. */
        acquire(&j);
        if (c11 ? thrd_create(&j.child, c11_worker, &j) != thrd_success :
                  pthread_create(&j.child, NULL, posix_worker, &j)) abort();
        int ok = attributes(j.child, PTHREAD_CREATE_JOINABLE);
        if (detached && (c11 ? thrd_detach(j.child) != thrd_success : pthread_detach(j.child))) abort();
        for (int i = 0; i < rounds; i++) {
            wait_for_step(&j, 2 * i + 1);
            ok = ok && j.step == 2 * i + 1 && j.observed && !j.destroyed;
            advance(&j);
        }
        wait_for_step(&j, 2 * rounds + 1);
        ok = ok && j.destroyed == 1 && pthread_getspecific(j.key) == &value;
        release(&j);
        if (!detached && c11) {
            int answer = 91;
            if (thrd_join(j.child, &answer) != thrd_success) abort();
            ok = ok && answer == value;
        } else if (!detached) {
            void *answer = &j;
            if (pthread_join(j.child, &answer)) abort();
            ok = ok && answer == (value ? &j.value : NULL);
        }
        if (pthread_key_delete(j.key)) abort();
        if (c11) {
            cnd_destroy(&j.condition);
            mtx_destroy(&j.mutex);
        } else if (pthread_cond_destroy(&j.ready) || pthread_mutex_destroy(&j.lock)) abort();
        return ok;
    }'''


def checks():
    for c11, prefix, wait in [(0, 'pthread_', 'pthread_cond_wait'), (1, 'thrd_', 'cnd_wait')]:
        yield prefix + 'create', 'separate kernel thread and independent TLS', f'ok=exercise({c11},0,0,7,1);'
        for rounds in (2, 17):
            yield wait, f'{rounds} predicate handoffs and mutex reacquisition', f'ok=exercise({c11},0,0,9,{rounds});'
        for value in ((0, -43, 2147483647) if c11 else (0, 1)):
            label = str(value) if c11 else ('address' if value else 'null')
            yield prefix + 'join', 'worker returns ' + label, f'ok=exercise({c11},0,0,{value},3);'
            yield prefix + 'exit', 'explicit exit with ' + label, f'ok=exercise({c11},1,0,{value},3);'
        for mode in (0, 1):
            label = 'explicit exit' if mode else 'normal return'
            yield prefix + 'detach', 'detached state and TLS cleanup on ' + label, f'ok=exercise({c11},{mode},1,5,2);'
    yield 'pthread_getattr_np', 'joinable stack on creator and worker', 'ok=exercise(0,0,0,17,4);'
    yield 'pthread_getattr_np', 'detached stack after live state change', 'ok=exercise(0,0,1,17,4);'
