"""Bionic lock state, ownership, recursion and absolute deadlines."""


def declarations():
    yield '#include <pthread.h>'
    yield '#include <time.h>'
    yield '''static void deadline(clockid_t clock, struct timespec *ts) {
        if (clock_gettime(clock,ts)) abort();
        ts->tv_nsec+=1000000;
        if (ts->tv_nsec>=1000000000) { ts->tv_nsec-=1000000000; ts->tv_sec++; }
    }
    static int reached(clockid_t clock, const struct timespec *ts) {
        struct timespec now;
        return !clock_gettime(clock,&now) && (now.tv_sec>ts->tv_sec ||
               (now.tv_sec==ts->tv_sec && now.tv_nsec>=ts->tv_nsec));
    }'''


def checks():
    default = 'pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER;'
    recursive = 'pthread_mutex_t m=PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;'
    checked = 'pthread_mutex_t m=PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP;'
    for kind, retry in [('NORMAL', 'EBUSY'), ('ERRORCHECK', 'EBUSY'), ('RECURSIVE', '0')]:
        extra = '' if retry == 'EBUSY' else '!pthread_mutex_unlock(&m) &&'
        yield 'pthread_mutex_init', kind + ' attribute survives destruction', f'''
            pthread_mutex_t m; pthread_mutexattr_t a;
            if(pthread_mutexattr_init(&a) || pthread_mutexattr_settype(&a,PTHREAD_MUTEX_{kind}) ||
               pthread_mutex_init(&m,&a) || pthread_mutexattr_destroy(&a)) return 10;
            ok=!pthread_mutex_lock(&m) && pthread_mutex_trylock(&m)=={retry} &&
               {extra} !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m);'''
    yield 'pthread_mutex_destroy', 'destroy and initialize the same object again', default + '''
        ok=!pthread_mutex_destroy(&m) && !pthread_mutex_init(&m,NULL) && !pthread_mutex_lock(&m) &&
           !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m);'''
    yield 'pthread_mutex_lock', 'error checking detects self-deadlock and preserves errno', checked + '''
        errno=EDOM;
        ok=!pthread_mutex_lock(&m) && pthread_mutex_lock(&m)==EDEADLK && errno==EDOM &&
           !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m);'''
    yield 'pthread_mutex_lock', 'recursive nesting and final release', recursive + '''
        int depth=0; while(depth<8 && !pthread_mutex_lock(&m)) depth++;
        ok=depth==8;
        while(depth>0) { if(pthread_mutex_unlock(&m)) return 11; depth--; }
        ok=ok && pthread_mutex_unlock(&m)==EPERM && !pthread_mutex_destroy(&m);'''
    yield 'pthread_mutex_trylock', 'Bionic recursion limit and recovery', recursive + '''
        for(int i=0;i<2048;i++) if(pthread_mutex_trylock(&m)) return 15;
        ok=pthread_mutex_trylock(&m)==EAGAIN && !pthread_mutex_unlock(&m) && !pthread_mutex_trylock(&m);
        for(int i=0;i<2048;i++) if(pthread_mutex_unlock(&m)) return 16;
        ok=ok && !pthread_mutex_destroy(&m);'''
    yield 'pthread_mutex_trylock', 'busy then available', default + '''
        ok=!pthread_mutex_trylock(&m) && pthread_mutex_trylock(&m)==EBUSY &&
           !pthread_mutex_unlock(&m) && !pthread_mutex_trylock(&m) &&
           !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m);'''
    yield 'pthread_mutex_unlock', 'error checking rejects missing ownership', checked + '''
        ok=pthread_mutex_unlock(&m)==EPERM && !pthread_mutex_lock(&m) && !pthread_mutex_unlock(&m) &&
           pthread_mutex_unlock(&m)==EPERM && !pthread_mutex_destroy(&m);'''
    for suffix, clock, argument in (('timedlock', 'CLOCK_REALTIME', ''),
                                    ('timedlock_monotonic_np', 'CLOCK_MONOTONIC', ''),
                                    ('clocklock', 'CLOCK_REALTIME', 'CLOCK_REALTIME,'),
                                    ('clocklock', 'CLOCK_MONOTONIC', 'CLOCK_MONOTONIC,')):
        name = 'pthread_mutex_' + suffix
        call = f'{name}(&m,{argument}&ts)'
        yield name, clock + ' immediate acquisition before timeout validation', default + '''
            struct timespec ts={0,0};''' + f'''
            ok=!{call} && !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m);'''
        yield name, clock + ' contended deadline keeps original lock', default + f'''
            struct timespec ts; if(pthread_mutex_lock(&m)) return 12;
            deadline({clock},&ts); errno=EDOM;
            ok={call}==ETIMEDOUT && errno==EDOM && reached({clock},&ts) &&
               pthread_mutex_trylock(&m)==EBUSY && !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m);'''
        yield name, clock + ' malformed deadline while busy', default + '''
            struct timespec ts={0,1000000000};''' + f'''
            ok=!pthread_mutex_lock(&m) && {call}==EINVAL && !pthread_mutex_unlock(&m) &&
               !pthread_mutex_destroy(&m);'''
    yield 'pthread_mutex_clocklock', 'invalid clock leaves mutex unlocked', default + '''
        struct timespec ts={0,0};
        ok=pthread_mutex_clocklock(&m,CLOCK_THREAD_CPUTIME_ID,&ts)==EINVAL &&
           !pthread_mutex_trylock(&m) && !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m);'''
    spin = '''pthread_spinlock_t s; if(pthread_spin_init(&s,PTHREAD_PROCESS_PRIVATE)) return 13;'''
    for name in ('init', 'lock', 'trylock', 'unlock', 'destroy'):
        yield 'pthread_spin_' + name, 'exclusive access followed by reuse', spin + '''
            ok=!pthread_spin_lock(&s) && pthread_spin_trylock(&s)==EBUSY && !pthread_spin_unlock(&s) &&
               !pthread_spin_trylock(&s) && !pthread_spin_unlock(&s) && !pthread_spin_destroy(&s);'''
    rw = 'pthread_rwlock_t r=PTHREAD_RWLOCK_INITIALIZER;'
    yield 'pthread_rwlock_init', 'writer preference attribute', '''
        pthread_rwlock_t r; pthread_rwlockattr_t a;
        ok=!pthread_rwlockattr_init(&a) && !pthread_rwlockattr_setkind_np(&a,PTHREAD_RWLOCK_PREFER_WRITER_NONRECURSIVE_NP) &&
           !pthread_rwlock_init(&r,&a) && !pthread_rwlockattr_destroy(&a) && !pthread_rwlock_wrlock(&r) &&
           !pthread_rwlock_unlock(&r) && !pthread_rwlock_destroy(&r);'''
    yield 'pthread_rwlock_destroy', 'reuse after destruction', rw + '''
        ok=!pthread_rwlock_destroy(&r) && !pthread_rwlock_init(&r,NULL) && !pthread_rwlock_tryrdlock(&r) &&
           !pthread_rwlock_unlock(&r) && !pthread_rwlock_destroy(&r);'''
    for name in ('rdlock', 'tryrdlock', 'trywrlock', 'unlock'):
        yield 'pthread_rwlock_' + name, 'two readers exclude a writer until the final release', rw + '''
            ok=!pthread_rwlock_rdlock(&r) && !pthread_rwlock_tryrdlock(&r) && pthread_rwlock_trywrlock(&r)==EBUSY &&
               !pthread_rwlock_unlock(&r) && pthread_rwlock_trywrlock(&r)==EBUSY && !pthread_rwlock_unlock(&r) &&
               !pthread_rwlock_trywrlock(&r) && !pthread_rwlock_unlock(&r) && !pthread_rwlock_destroy(&r);'''
    yield 'pthread_rwlock_tryrdlock', 'both tries are busy under the write lock', rw + '''
        ok=!pthread_rwlock_wrlock(&r) && pthread_rwlock_tryrdlock(&r)==EBUSY &&
           pthread_rwlock_trywrlock(&r)==EBUSY && !pthread_rwlock_unlock(&r) && !pthread_rwlock_destroy(&r);'''
    yield 'pthread_rwlock_wrlock', 'writer deadlock detection', rw + '''
        ok=!pthread_rwlock_wrlock(&r) && pthread_rwlock_rdlock(&r)==EDEADLK &&
           pthread_rwlock_wrlock(&r)==EDEADLK && !pthread_rwlock_unlock(&r) && !pthread_rwlock_destroy(&r);'''
    for mode in ('rdlock', 'wrlock'):
        for prefix, suffix, clock, argument in (('timed', '', 'CLOCK_REALTIME', ''),
                                                ('timed', '_monotonic_np', 'CLOCK_MONOTONIC', ''),
                                                ('clock', '', 'CLOCK_MONOTONIC', 'CLOCK_MONOTONIC,'),
                                                ('clock', '', 'CLOCK_REALTIME', 'CLOCK_REALTIME,')):
            name = 'pthread_rwlock_' + prefix + mode + suffix
            call = f'{name}(&r,{argument}&ts)'
            yield name, clock + ' available with past deadline', rw + '''
                struct timespec ts={0,0};''' + f'''
                ok=!{call} && !pthread_rwlock_unlock(&r) && !pthread_rwlock_destroy(&r);'''
            if mode == 'rdlock':
                yield name, clock + ' writer cannot take read lock', rw + '''
                    struct timespec ts={0,0};''' + f'''
                    ok=!pthread_rwlock_wrlock(&r) && {call}==EDEADLK && !pthread_rwlock_unlock(&r) &&
                       !pthread_rwlock_destroy(&r);'''
            else:
                yield name, clock + ' upgrade times out with read lock held', rw + f'''
                    struct timespec ts; if(pthread_rwlock_rdlock(&r)) return 14;
                    deadline({clock},&ts);
                    ok={call}==ETIMEDOUT && reached({clock},&ts) && pthread_rwlock_trywrlock(&r)==EBUSY &&
                       !pthread_rwlock_unlock(&r) && !pthread_rwlock_destroy(&r);'''
