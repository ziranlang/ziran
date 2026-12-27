"""Verify bounded semaphores and timed waits with no other runnable image thread."""


def declarations():
    yield '#include <semaphore.h>'
    yield '#include <limits.h>'


def checks():
    empty = 'sem_t s; if(sem_init(&s,0,0)) return 20;'
    for n in ('0', '1', '73', 'SEM_VALUE_MAX'):
        yield 'sem_init', 'initial count ' + n, f'''
            sem_t s; int n=-1;
            ok=!sem_init(&s,0,{n}) && !sem_getvalue(&s,&n) && n=={n} && !sem_destroy(&s);'''
    yield 'sem_init', 'out of range', '''
        sem_t s; errno=0; ok=sem_init(&s,0,SEM_VALUE_MAX+1u)==-1 && errno==EINVAL;'''
    yield 'sem_destroy', 'destroy with surplus permits and reuse', empty + '''
        ok=!sem_post(&s) && !sem_destroy(&s) && !sem_init(&s,0,0) &&
           sem_trywait(&s)==-1 && errno==EAGAIN && !sem_destroy(&s);'''
    yield 'sem_getvalue', 'balanced and unbalanced operations', empty + '''
        int n=-1; ok=!sem_post(&s) && !sem_post(&s) && !sem_getvalue(&s,&n) && n==2 &&
            !sem_wait(&s) && !sem_getvalue(&s,&n) && n==1 && !sem_trywait(&s) &&
            !sem_getvalue(&s,&n) && !n && !sem_destroy(&s);'''
    yield 'sem_post', 'overflow leaves the maximum intact', '''
        sem_t s; int n=-1; if(sem_init(&s,0,SEM_VALUE_MAX)) return 21;
        ok=sem_post(&s)==-1 && errno==EOVERFLOW && !sem_getvalue(&s,&n) && n==SEM_VALUE_MAX &&
           !sem_trywait(&s) && !sem_post(&s) && !sem_destroy(&s);'''
    yield 'sem_trywait', 'no permit then one permit', empty + '''
        ok=sem_trywait(&s)==-1 && errno==EAGAIN && !sem_post(&s) && !sem_trywait(&s) &&
           sem_trywait(&s)==-1 && errno==EAGAIN && !sem_destroy(&s);'''
    yield 'sem_wait', 'consume previously posted permits exactly once', empty + '''
        int n=-1; for(int i=0;i<16;i++) if(sem_post(&s)) return 22;
        for(int i=0;i<16;i++) if(sem_wait(&s)) return 23;
        ok=!sem_getvalue(&s,&n) && n==0 && !sem_destroy(&s);'''
    for name, clock, argument in (('sem_timedwait', 'CLOCK_REALTIME', ''),
                                  ('sem_timedwait_monotonic_np', 'CLOCK_MONOTONIC', ''),
                                  ('sem_clockwait', 'CLOCK_MONOTONIC', 'CLOCK_MONOTONIC,'),
                                  ('sem_clockwait', 'CLOCK_REALTIME', 'CLOCK_REALTIME,')):
        call = f'{name}(&s,{argument}&ts)'
        yield name, clock + ' consume even with expired deadline', empty + '''
            struct timespec ts={0,0}; int n=-1;''' + f'''
            ok=!sem_post(&s) && !{call} && !sem_getvalue(&s,&n) && !n && !sem_destroy(&s);'''
        yield name, clock + ' empty finite timeout and reuse', empty + f'''
            struct timespec ts; deadline({clock},&ts);
            ok={call}==-1 && errno==ETIMEDOUT && reached({clock},&ts) &&
               !sem_post(&s) && !sem_trywait(&s) && !sem_destroy(&s);'''
        yield name, clock + ' invalid timeout', empty + '''
            struct timespec ts={0,-1};''' + f'''
            ok={call}==-1 && errno==EINVAL && !sem_destroy(&s);'''
    # Bionic returns EINVAL directly for an unsupported clock, even with a permit.
    for clock in ('CLOCK_THREAD_CPUTIME_ID', 'CLOCK_BOOTTIME', '-1'):
        yield 'sem_clockwait', 'unsupported clock ' + clock, empty + '''
            struct timespec ts={0,0}; errno=EDOM;''' + f'''
            ok=sem_clockwait(&s,{clock},&ts)==EINVAL && errno==EDOM && !sem_post(&s) &&
               sem_clockwait(&s,{clock},&ts)==EINVAL && errno==EDOM && !sem_trywait(&s) && !sem_destroy(&s);'''
    for name in ('init', 'wait', 'destroy'):
        yield 'pthread_barrier_' + name, 'single participant receives serial return on every cycle', '''
            pthread_barrier_t b;
            ok=!pthread_barrier_init(&b,NULL,1) && pthread_barrier_wait(&b)==PTHREAD_BARRIER_SERIAL_THREAD &&
               pthread_barrier_wait(&b)==PTHREAD_BARRIER_SERIAL_THREAD && !pthread_barrier_destroy(&b);'''
    yield 'pthread_barrier_init', 'zero participants', '''
        pthread_barrier_t b; ok=pthread_barrier_init(&b,NULL,0)==EINVAL;'''
    mutex = 'pthread_mutex_t m=PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP;'
    cond = 'pthread_cond_t c=PTHREAD_COND_INITIALIZER;'
    for name in ('signal', 'broadcast'):
        yield 'pthread_cond_' + name, 'notification before wait is not a permit', mutex + cond + '''
            struct timespec ts={0,0};''' + f'''
            ok=!pthread_cond_{name}(&c) && !pthread_mutex_lock(&m) &&
               pthread_cond_timedwait(&c,&m,&ts)==ETIMEDOUT && !pthread_mutex_unlock(&m) &&
               !pthread_mutex_destroy(&m) && !pthread_cond_destroy(&c);'''
    yield 'pthread_cond_init', 'use monotonic clock selected by attributes', mutex + '''
        pthread_cond_t c; pthread_condattr_t a; struct timespec ts;
        if(pthread_condattr_init(&a) || pthread_condattr_setclock(&a,CLOCK_MONOTONIC) ||
           pthread_cond_init(&c,&a) || pthread_condattr_destroy(&a) || pthread_mutex_lock(&m)) return 24;
        deadline(CLOCK_MONOTONIC,&ts);
        ok=pthread_cond_timedwait(&c,&m,&ts)==ETIMEDOUT && reached(CLOCK_MONOTONIC,&ts) &&
           !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m) && !pthread_cond_destroy(&c);'''
    yield 'pthread_cond_destroy', 'reuse after notifications', cond + '''
        ok=!pthread_cond_broadcast(&c) && !pthread_cond_destroy(&c) && !pthread_cond_init(&c,NULL) &&
           !pthread_cond_signal(&c) && !pthread_cond_destroy(&c);'''
    for name, clock, argument in (('pthread_cond_timedwait', 'CLOCK_REALTIME', ''),
                                  ('pthread_cond_timedwait_monotonic_np', 'CLOCK_MONOTONIC', ''),
                                  ('pthread_cond_clockwait', 'CLOCK_MONOTONIC', 'CLOCK_MONOTONIC,'),
                                  ('pthread_cond_clockwait', 'CLOCK_REALTIME', 'CLOCK_REALTIME,')):
        call = f'{name}(&c,&m,{argument}&ts)'
        yield name, clock + ' timeout restores mutex ownership', mutex + cond + f'''
            struct timespec ts; if(pthread_mutex_lock(&m)) return 25;
            deadline({clock},&ts);
            ok={call}==ETIMEDOUT && reached({clock},&ts) && pthread_mutex_lock(&m)==EDEADLK &&
               !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m) && !pthread_cond_destroy(&c);'''
        yield name, clock + ' malformed deadline leaves mutex held', mutex + cond + '''
            struct timespec ts={0,1000000000};''' + f'''
            ok=!pthread_mutex_lock(&m) && {call}==EINVAL && pthread_mutex_lock(&m)==EDEADLK &&
               !pthread_mutex_unlock(&m) && !pthread_mutex_destroy(&m) && !pthread_cond_destroy(&c);'''
