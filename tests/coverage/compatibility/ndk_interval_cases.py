"""Exercise relative time, replacement, invalid inputs and blocked delivery."""


def declarations():
    yield '#include <signal.h>'
    yield '#include <sys/time.h>'
    yield '#include <unistd.h>'
    yield '''
static int idle(const struct itimerval *t) {
    return !t->it_interval.tv_sec && !t->it_interval.tv_usec &&
           !t->it_value.tv_sec && !t->it_value.tv_usec;
}
static int running(const struct itimerval *t,int sec,int usec) {
    return t->it_interval.tv_sec==sec && t->it_interval.tv_usec==usec &&
           t->it_value.tv_sec>=50 && t->it_value.tv_sec<=61 &&
           t->it_value.tv_usec>=0 && t->it_value.tv_usec<1000000;
}'''


START = '''
    struct itimerval off={{0,0},{0,0}}, first={{3,250000},{60,500000}},
                     second={{5,500000},{60,0}}, prior, now;
    memset(&prior,0x55,sizeof prior);memset(&now,0xaa,sizeof now);errno=71;'''


def checks():
    for which in ('ITIMER_REAL', 'ITIMER_VIRTUAL', 'ITIMER_PROF'):
        end = f'\n    if(setitimer({which},&off,NULL))return 90;'
        yield 'getitimer', 'initial state ' + which, START + f'''
            ok=!getitimer({which},&now) && idle(&now) && errno==71;'''
        yield 'getitimer', 'read preserves armed timer ' + which, START + f'''
            ok=!setitimer({which},&first,NULL) && !getitimer({which},&now) &&
               running(&now,3,250000) && !getitimer({which},&prior) && running(&prior,3,250000) &&
               (prior.it_value.tv_sec<now.it_value.tv_sec || (prior.it_value.tv_sec==now.it_value.tv_sec &&
                prior.it_value.tv_usec<=now.it_value.tv_usec));''' + end
        yield 'setitimer', 'replace and disarm ' + which, START + f'''
            ok=!setitimer({which},&first,&prior) && idle(&prior) && errno==71 &&
               !setitimer({which},&second,&prior) && running(&prior,3,250000) &&
               !setitimer({which},&off,&prior) && running(&prior,5,500000) &&
               !getitimer({which},&now) && idle(&now);''' + end
        yield 'setitimer', 'aliased old and new values ' + which, START + f'''
            ok=!setitimer({which},&first,NULL) && !setitimer({which},&second,&second) &&
               running(&second,3,250000) && !getitimer({which},&now) && running(&now,5,500000);''' + end
        for field in ('it_interval', 'it_value'):
            for part, value in [('tv_sec', -1), ('tv_usec', -1), ('tv_usec', 1000000)]:
                yield 'setitimer', f'{which} invalid {field}.{part} = {value}', START + f'''
                    second.{field}.{part}={value};
                    ok=!setitimer({which},&first,NULL) && setitimer({which},&second,&prior)==-1 &&
                       errno==EINVAL && !getitimer({which},&now) && running(&now,3,250000);''' + end
    for which in (-1, 3, 1000):
        yield 'getitimer', f'invalid timer {which}', START + f'''
            prior=now;
            ok=getitimer({which},&now)==-1 && errno==EINVAL && !memcmp(&prior,&now,sizeof now);'''
        yield 'setitimer', f'invalid timer {which}', START + f'''
            prior=now;
            ok=setitimer({which},&first,&now)==-1 && errno==EINVAL && !memcmp(&prior,&now,sizeof now);'''
    yield 'getitimer', 'simultaneous independent process timers', START + '''
        struct itimerval third={{7,750000},{60,0}};
        ok=!setitimer(ITIMER_REAL,&first,NULL) && !setitimer(ITIMER_VIRTUAL,&second,NULL) &&
           !setitimer(ITIMER_PROF,&third,NULL) && !getitimer(ITIMER_REAL,&now) && running(&now,3,250000) &&
           !getitimer(ITIMER_VIRTUAL,&now) && running(&now,5,500000) &&
           !getitimer(ITIMER_PROF,&now) && running(&now,7,750000);
        for(int i=0;i<3;i++)if(setitimer(i,&off,NULL))return 91;'''
    for sec in (30, 60, 300):
        yield 'alarm', f'install, replace and cancel {sec} seconds', START + f'''
            ok=!alarm({sec}) && errno==71 && alarm(60)=={sec} && !getitimer(ITIMER_REAL,&now) &&
               running(&now,0,0) && alarm(0)==60 && !alarm(0);
            alarm(0);'''
    for usec, expected in [(250000, 61), (750000, 61)]:
        yield 'alarm', f'round remaining time at {usec} microseconds', START + f'''
            first.it_value.tv_usec={usec};
            ok=!setitimer(ITIMER_REAL,&first,NULL) && alarm(0)=={expected} &&
               !getitimer(ITIMER_REAL,&now) && idle(&now);
            alarm(0);'''
    for interval in (0, 50000):
        yield 'setitimer', f'blocked SIGALRM delivery with interval {interval}', START + f'''
            sigset64_t set, saved;siginfo_t info;
            struct timespec timeout={{1,0}};
            sigemptyset64(&set);sigaddset64(&set,SIGALRM);
            if(sigprocmask64(SIG_BLOCK,&set,&saved))return 92;
            first.it_interval.tv_sec=0;first.it_interval.tv_usec={interval};
            first.it_value.tv_sec=0;first.it_value.tv_usec=2000;
            ok=!setitimer(ITIMER_REAL,&first,NULL) && sigtimedwait64(&set,&info,&timeout)==SIGALRM &&
               info.si_signo==SIGALRM && info.si_code==SI_KERNEL && info.si_pid==0 && info.si_uid==0 &&
               !getitimer(ITIMER_REAL,&now) && now.it_interval.tv_usec=={interval} &&
               !now.it_interval.tv_sec && !now.it_value.tv_sec && now.it_value.tv_usec<={interval};
            if(setitimer(ITIMER_REAL,&off,NULL))return 93;
            timeout.tv_sec=0;
            while(sigtimedwait64(&set,&info,&timeout)==SIGALRM){{}}
            if(sigprocmask64(SIG_SETMASK,&saved,NULL))return 94;'''
    for which in ('ITIMER_REAL', 'ITIMER_VIRTUAL', 'ITIMER_PROF'):
        sec, usec = (0, 0) if which == 'ITIMER_REAL' else (3, 250000)
        yield 'setitimer', 'zero initial deadline with nonzero interval ' + which, START + f'''
            first.it_value=off.it_value;
            ok=!setitimer({which},&first,NULL) && !getitimer({which},&now) &&
               !now.it_value.tv_sec && !now.it_value.tv_usec && now.it_interval.tv_sec=={sec} &&
               now.it_interval.tv_usec=={usec};
            if(setitimer({which},&off,NULL))return 95;'''
