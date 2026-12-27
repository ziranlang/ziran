"""Compare clock domains and resolution without comparing live timestamps."""


def declarations():
    yield '#include <time.h>'
    yield '#include <sys/time.h>'
    yield '''static int normalized(const struct timespec *t) {
        return t->tv_sec>=0 && t->tv_nsec>=0 && t->tv_nsec<1000000000;
    }
    static int ordered(const struct timespec *a,const struct timespec *b) {
        return a->tv_sec<b->tv_sec || (a->tv_sec==b->tv_sec && a->tv_nsec<=b->tv_nsec);
    }'''


def checks():
    setup = 'struct timespec a={-1,-1},b={-1,-1}; errno=EDOM;'
    for clock in ('CLOCK_REALTIME', 'CLOCK_MONOTONIC', 'CLOCK_PROCESS_CPUTIME_ID', 'CLOCK_THREAD_CPUTIME_ID',
                  'CLOCK_BOOTTIME', 'CLOCK_MONOTONIC_RAW', 'CLOCK_REALTIME_COARSE', 'CLOCK_MONOTONIC_COARSE'):
        yield 'clock_gettime', clock, setup + f'''
            ok=!clock_gettime({clock},&a) && !clock_gettime({clock},&b) && errno==EDOM &&
               normalized(&a) && normalized(&b) && ordered(&a,&b);'''
        yield 'clock_getres', clock, setup + f'''
            ok=!clock_getres({clock},&a) && !clock_getres({clock},NULL) && errno==EDOM &&
               normalized(&a) && (a.tv_nsec || a.tv_sec);'''
    for name in ('clock_gettime', 'clock_getres'):
        yield name, 'invalid clock leaves output untouched', setup + f'''
            ok={name}(123456,&a)==-1 && errno==EINVAL && a.tv_sec==-1 && a.tv_nsec==-1;'''
    for base, clock in [('TIME_UTC', 'CLOCK_REALTIME'), ('TIME_MONOTONIC', 'CLOCK_MONOTONIC'),
                        ('TIME_ACTIVE', 'CLOCK_PROCESS_CPUTIME_ID'), ('TIME_THREAD_ACTIVE', 'CLOCK_THREAD_CPUTIME_ID')]:
        yield 'timespec_get', base, setup + f'''
            struct timespec c={{-1,-1}};
            ok=!clock_gettime({clock},&a) && timespec_get(&b,{base})=={base} && !clock_gettime({clock},&c) &&
               errno==EDOM && normalized(&b) && ordered(&a,&b) && ordered(&b,&c);'''
        yield 'timespec_getres', base, setup + f'''
            ok=!clock_getres({clock},&a) && timespec_getres(&b,{base})=={base} && errno==EDOM &&
               normalized(&b) && a.tv_sec==b.tv_sec && a.tv_nsec==b.tv_nsec;'''
    for name in ('timespec_get', 'timespec_getres'):
        for base in (0, 123457):
            yield name, f'invalid base {base}', setup + f'''
                ok=!{name}(&a,{base}) && errno==EINVAL && a.tv_sec==-1 && a.tv_nsec==-1;'''
    yield 'gettimeofday', 'microseconds bracketed by realtime reads', setup + '''
        struct timeval tv={-1,-1};
        ok=!clock_gettime(CLOCK_REALTIME,&a) && !gettimeofday(&tv,NULL) && !clock_gettime(CLOCK_REALTIME,&b) &&
           errno==EDOM && tv.tv_usec>=0 && tv.tv_usec<1000000 &&
           (tv.tv_sec>a.tv_sec || (tv.tv_sec==a.tv_sec && tv.tv_usec>=a.tv_nsec/1000)) &&
           (tv.tv_sec<b.tv_sec || (tv.tv_sec==b.tv_sec && tv.tv_usec<=b.tv_nsec/1000));'''
    yield 'gettimeofday', 'consistent with time', '''
        struct timeval tv={-1,-1}; time_t start=time(NULL);
        ok=start>0 && !gettimeofday(&tv,NULL) && tv.tv_sec>=start && tv.tv_sec<=time(NULL);'''
    yield 'clock_getcpuclockid', 'read the current process clock', setup + '''
        clockid_t c=0;
        ok=!clock_getcpuclockid(0,&c) && errno==EDOM && !clock_gettime(c,&a) && normalized(&a) &&
           !clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&b) && ordered(&a,&b);'''
    yield 'clock_getcpuclockid', 'missing process preserves errno and output', '''
        clockid_t c=99; errno=EDOM;
        ok=clock_getcpuclockid(100000000,&c)==ESRCH && errno==EDOM && c==99;'''
