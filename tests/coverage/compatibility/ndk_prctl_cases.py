"""Check the calling thread's actual kernel name through prctl and pthreads."""


def declarations():
    yield '#include <pthread.h>'
    yield '#include <sys/prctl.h>'
    yield r'''
    static int name_matches(const char *expected) {
        char observed[17], other[17];
        memset(observed, 1, sizeof observed);
        memset(other, 1, sizeof other);
        return !prctl(PR_GET_NAME, observed, 0L, 0L, 0L) &&
               !pthread_getname_np(pthread_self(), other, 16) &&
               observed[16] == 1 && other[16] == 1 &&
               !strncmp(observed, expected, 16) && !strncmp(other, expected, 16);
    }
    static int renamed(const char *name, const char *expected) {
        char saved[16];
        if (pthread_getname_np(pthread_self(), saved, sizeof saved)) abort();
        int ok = !prctl(PR_SET_NAME, name, 0L, 0L, 0L) && name_matches(expected);
        if (pthread_setname_np(pthread_self(), saved) || !name_matches(saved)) abort();
        return ok;
    }
    static int failed_name(int op) {
        char saved[16];
        if (pthread_getname_np(pthread_self(), saved, sizeof saved)) abort();
        errno = 0;
        return prctl(op, (char *)NULL, 0L, 0L, 0L) == -1 && errno == EFAULT && name_matches(saved);
    }
    static int stored_bytes(void) {
        char saved[16], observed[17];
        char name[17] = "12345678901234";
        name[14] = (char)0xc3;
        name[15] = (char)0xa9;
        if (pthread_getname_np(pthread_self(), saved, sizeof saved)) abort();
        memset(observed, 1, sizeof observed);
        errno = EDOM;
        int ok = !prctl(PR_SET_NAME, name, 0L, 0L, 0L) && errno == EDOM &&
                 !prctl(PR_GET_NAME, observed, 0L, 0L, 0L) && errno == EDOM &&
                 !memcmp(observed, name, 15) && !observed[15] && observed[16] == 1;
        if (pthread_setname_np(pthread_self(), saved) || !name_matches(saved)) abort();
        return ok;
    }
    static int from_pthread(void) {
        char saved[16], observed[17], expected[16] = "ZX";
        if (pthread_getname_np(pthread_self(), saved, sizeof saved)) abort();
        memset(observed, 1, sizeof observed);
        int ok = !pthread_setname_np(pthread_self(), "ZX") &&
                 !prctl(PR_GET_NAME, observed, 0L, 0L, 0L) && observed[16] == 1 &&
                 !memcmp(observed, expected, 16);
        if (pthread_setname_np(pthread_self(), saved) || !name_matches(saved)) abort();
        return ok;
    }'''


def checks():
    for name in ('ndk-probe', '123456789abcdef', '123456789abcdef-overflow', ''):
        yield 'prctl', f'set and restore {len(name)} byte thread name', f'ok = renamed("{name}", "{name[:15]}");'
    yield 'prctl', 'invalid operation preserves thread name', '''
        char saved[16];
        if (pthread_getname_np(pthread_self(), saved, sizeof saved)) abort();
        errno = 0;
        ok = prctl(-1, 0L, 0L, 0L, 0L) == -1 && errno == EINVAL && name_matches(saved);'''
    for op in ('PR_GET_NAME', 'PR_SET_NAME'):
        yield 'prctl', op + ' rejects null without changing the thread name', f'ok = failed_name({op});'
    yield 'prctl', 'truncate at a byte boundary and preserve errno on success', 'ok = stored_bytes();'
    yield 'prctl', 'read back a pthread name with 16-byte padding', 'ok = from_pthread();'
