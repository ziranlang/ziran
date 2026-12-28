"""Legacy Bionic LP32 timeout entry points, omitted from modern pthread.h."""

import ndk_lock_cases


def declarations():
    yield from ndk_lock_cases.declarations()
    yield '''#ifdef __ANDROID__
    int pthread_cond_timedwait_monotonic(pthread_cond_t *, pthread_mutex_t *, const struct timespec *);
    int pthread_cond_timedwait_relative_np(pthread_cond_t *, pthread_mutex_t *, const struct timespec *);
    int pthread_cond_timeout_np(pthread_cond_t *, pthread_mutex_t *, unsigned);
    int pthread_mutex_lock_timeout_np(pthread_mutex_t *, unsigned);
    #endif'''


def checks():
    name = 'pthread_mutex_lock_timeout_np'
    for ms in (0, 2):
        yield name, f'free lock, {ms} ms', f'''
            pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER;
            errno=EDOM;
            ok=!{name}(&m,{ms}) && errno==EDOM && pthread_mutex_trylock(&m)==EBUSY &&
               !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m);'''
        elapsed = 'reached(CLOCK_MONOTONIC,&until) &&' if ms else ''
        yield name, f'busy lock, {ms} ms', f'''
            pthread_mutex_t m=PTHREAD_MUTEX_INITIALIZER;
            struct timespec until;
            if(pthread_mutex_lock(&m)) return 10;
            deadline(CLOCK_MONOTONIC,&until);
            errno=EDOM;
            ok={name}(&m,{ms})==EBUSY && errno==EDOM && {elapsed}
               pthread_mutex_trylock(&m)==EBUSY && !pthread_mutex_unlock(&m) &&
               !pthread_mutex_trylock(&m) && !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m);'''
    yield name, 'error checking preserves ownership', '''
        pthread_mutex_t m=PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP;
        ok=!pthread_mutex_lock(&m) && pthread_mutex_lock_timeout_np(&m,2)==EDEADLK &&
           !pthread_mutex_unlock(&m) && pthread_mutex_unlock(&m)==EPERM && !pthread_mutex_destroy(&m);'''
    yield name, 'recursive lock gains one level', '''
        pthread_mutex_t m=PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
        ok=!pthread_mutex_lock(&m) && !pthread_mutex_lock_timeout_np(&m,0) &&
           !pthread_mutex_unlock(&m) && !pthread_mutex_unlock(&m) &&
           pthread_mutex_unlock(&m)==EPERM && !pthread_mutex_destroy(&m);'''
    for attr in ('CLOCK_REALTIME', 'CLOCK_MONOTONIC'):
        setup = f'''
            pthread_condattr_t a; pthread_cond_t c;
            pthread_mutex_t m=PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP;
            struct timespec until, ts={{0,0}};
            if(pthread_condattr_init(&a) || pthread_condattr_setclock(&a,{attr}) ||
               pthread_cond_init(&c,&a) || pthread_condattr_destroy(&a) || pthread_mutex_lock(&m)) return 11;
            deadline(CLOCK_MONOTONIC,&until);'''
        for suffix, case, init, arg, result, timed in (
                ('timedwait_monotonic', 'past', '', '&ts', 'ETIMEDOUT', False),
                ('timedwait_monotonic', 'future', '', '&until', 'ETIMEDOUT', True),
                ('timedwait_monotonic', 'invalid nanoseconds', 'ts.tv_nsec=1000000000;', '&ts', 'EINVAL', False),
                ('timedwait_relative_np', 'zero', '', '&ts', 'ETIMEDOUT', False),
                ('timedwait_relative_np', 'positive', 'ts.tv_nsec=2000000;', '&ts', 'ETIMEDOUT', True),
                ('timedwait_relative_np', 'expired', 'ts.tv_sec=-1;', '&ts', 'ETIMEDOUT', False),
                ('timeout_np', 'zero', '', '0', 'ETIMEDOUT', False),
                ('timeout_np', 'positive', '', '2', 'ETIMEDOUT', True)):
            name = 'pthread_cond_' + suffix
            elapsed = 'reached(CLOCK_MONOTONIC,&until) &&' if timed else ''
            yield name, f'{attr} {case}', setup + f'''
                {init}
                struct timespec saved=ts;
                errno=EDOM;
                ok={name}(&c,&m,{arg})=={result} && errno==EDOM && {elapsed}
                   ts.tv_sec==saved.tv_sec && ts.tv_nsec==saved.tv_nsec &&
                   pthread_mutex_trylock(&m)==EBUSY && !pthread_mutex_unlock(&m) &&
                   !pthread_mutex_destroy(&m) && !pthread_cond_destroy(&c);'''
