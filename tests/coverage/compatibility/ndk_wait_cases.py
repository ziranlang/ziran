"""Check real expiration against a monotonic lower bound, never a scheduler deadline."""


def declarations():
    yield '#include <time.h>'
    yield '#include <unistd.h>'
    yield '''static int waited(const struct timespec *start,long ns) {
        struct timespec end;
        if(clock_gettime(CLOCK_MONOTONIC,&end)) return 0;
        if(end.tv_sec==start->tv_sec) return end.tv_nsec-start->tv_nsec>=ns;
        if(end.tv_sec==start->tv_sec+1) return 1000000000L-start->tv_nsec+end.tv_nsec>=ns;
        return end.tv_sec>start->tv_sec+1;
    }'''


START = '''struct timespec start;
    if(clock_gettime(CLOCK_MONOTONIC,&start)) return 70;
    errno=EDOM;'''


def checks():
    for name, call in [('nanosleep', 'nanosleep(&t,&rem)'),
                       ('clock_nanosleep', 'clock_nanosleep(CLOCK_MONOTONIC,0,&t,&rem)')]:
        for invalid in ('-1,0', '0,-1', '0,1000000000'):
            expected = '-1 && errno==EINVAL' if name == 'nanosleep' else 'EINVAL && errno==EDOM'
            yield name, 'invalid ' + invalid, f'''
                struct timespec t={{{invalid}}},rem={{3,4}}; errno=EDOM;
                ok={call}=={expected} && rem.tv_sec==3 && rem.tv_nsec==4;'''
        yield name, 'relative sleep preserves remainder on success', START + f'''
            struct timespec t={{0,1000000}},rem={{3,4}};
            ok=!{call} && errno==EDOM && waited(&start,1000000) && rem.tv_sec==3 && rem.tv_nsec==4 &&
               !t.tv_sec && t.tv_nsec==1000000;'''
    yield 'clock_nanosleep', 'absolute monotonic deadline', START + '''
        struct timespec t=start; t.tv_nsec+=1000000;
        if(t.tv_nsec>=1000000000) { t.tv_sec++; t.tv_nsec-=1000000000; }
        ok=!clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&t,NULL) && errno==EDOM && waited(&start,1000000);'''
    for clock, error in [('CLOCK_THREAD_CPUTIME_ID', 'EINVAL'), ('CLOCK_MONOTONIC_RAW', 'ENOTSUP'), ('123456', 'EINVAL')]:
        yield 'clock_nanosleep', 'unsupported clock ' + clock, f'''
            struct timespec t={{0,0}}; errno=EDOM;
            ok=clock_nanosleep({clock},0,&t,NULL)=={error} && errno==EDOM;'''
    yield 'usleep', 'one millisecond', START + 'ok=!usleep(1000) && errno==EDOM && waited(&start,1000000);'
    yield 'usleep', 'zero duration', 'errno=EDOM; ok=!usleep(0) && errno==EDOM;'
    yield 'sleep', 'no seconds remaining', 'errno=EDOM; ok=sleep(0)==0 && errno==EDOM;'
    for op in ('poll', 'ppoll', 'ppoll64'):
        for checked in (False, True):
            name = f'__{op}_chk' if checked else op
            args = '1' if op == 'poll' else '&t,NULL'
            extra = ',sizeof item' if checked else ''
            yield name, 'finite wait clears ignored descriptor', START + f'''
                struct timespec t={{0,1000000}}; struct pollfd item={{-1,POLLIN,33}};
                ok=!{name}(&item,1,{args}{extra}) && !item.revents && waited(&start,1000000) && t.tv_nsec==1000000;'''
    yield 'select', 'expired timeout becomes zero', START + '''
        struct timeval tv={0,1000};
        ok=!select(0,NULL,NULL,NULL,&tv) && waited(&start,1000000) && !tv.tv_sec && !tv.tv_usec;'''
    for name in ('pselect', 'pselect64'):
        yield name, 'expired timeout is preserved', START + f'''
            struct timespec t={{0,1000000}};
            ok=!{name}(0,NULL,NULL,NULL,&t,NULL) && waited(&start,1000000) && !t.tv_sec && t.tv_nsec==1000000;'''
    for name in ('epoll_wait', 'epoll_pwait', 'epoll_pwait64', 'epoll_pwait2', 'epoll_pwait2_64'):
        args = '&t,NULL' if 'pwait2' in name else '1' if name == 'epoll_wait' else '1,NULL'
        yield name, 'empty queue expires without an event', '''
            int ep=epoll_create1(0); if(ep<0) return 71;
            struct timespec t={0,1000000}; struct epoll_event out={0}; out.data.u32=42;''' + START + f'''
            ok=!{name}(ep,&out,1,{args}) && waited(&start,1000000) && out.data.u32==42 && t.tv_nsec==1000000;
            if(close(ep)) return 72;'''
