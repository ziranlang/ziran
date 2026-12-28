"""Compare raw signal sets, bounded pending reads, waits and restoration."""


def declarations():
    yield '#include <signal.h>'
    yield '#include <time.h>'
    yield '#include <unistd.h>'
    yield '''#ifdef __ANDROID__
    int __rt_sigprocmask(int, const sigset64_t *, sigset64_t *, size_t);
    int __rt_sigpending(sigset64_t *, size_t);
    int __rt_sigtimedwait(const sigset64_t *, siginfo_t *, const struct timespec *, size_t);
    int __rt_sigsuspend(const sigset64_t *, size_t);
    #endif
    static volatile sig_atomic_t hits;
    static void caught(int sig) { if (sig==SIGUSR1) ++hits; }'''


def checks():
    setup = '''
        sigset64_t prior, set, change, out;
        struct timespec zero={0,0};
        if (sigemptyset64(&set) || sigaddset64(&set,SIGUSR1) || sigaddset64(&set,SIGRTMIN) ||
            sigprocmask64(SIG_BLOCK,&set,&prior)) return 71;
        memset(&out,0xa5,sizeof out); errno=57;'''
    restore = ' if (sigprocmask64(SIG_SETMASK,&prior,NULL)) return 72;'
    raw = '__rt_sigprocmask'
    for bit in (1, 9, 19, 31, 32, 33, 41, 42, 64):
        yield raw, f'set, inspect and clear signal {bit}', setup + f'''
            if (sigemptyset64(&change) || sigaddset64(&change,{bit})) return 73;
            ok=!__rt_sigprocmask(SIG_SETMASK,&change,&out,8) && errno==57 &&
               sigismember64(&out,SIGUSR1)==1 && sigismember64(&out,SIGRTMIN)==1 &&
               !__rt_sigprocmask(-1,NULL,&out,8) && sigismember64(&out,{bit})=={int(bit not in (9,19))} &&
               !__rt_sigprocmask(SIG_UNBLOCK,&change,NULL,8) && !__rt_sigprocmask(0,NULL,&out,8) &&
               !sigismember64(&out,{bit});''' + restore
    yield raw, 'raw block and restore previous mask', setup + """
        if (sigemptyset64(&change) || sigaddset64(&change,SIGUSR2)) return 80;
        ok=!__rt_sigprocmask(SIG_BLOCK,&change,&out,8) && !sigismember64(&out,SIGUSR2) &&
           sigismember64(&out,SIGUSR1)==1 && !__rt_sigprocmask(SIG_SETMASK,&out,&change,8) &&
           sigismember64(&change,SIGUSR2)==1 && !__rt_sigprocmask(0,NULL,&change,8) &&
           !memcmp(&out,&change,sizeof out);""" + restore
    yield raw, 'query after raise preserves direct mask bits', setup + """
        if (sigaddset64(&set,33) || __rt_sigprocmask(SIG_SETMASK,&set,NULL,8) || raise(SIGUSR1)) return 81;
        ok=!__rt_sigprocmask(0,NULL,&out,8) && !sigismember64(&out,32) && sigismember64(&out,33)==1 &&
           __rt_sigtimedwait(&set,NULL,&zero,8)==SIGUSR1;""" + restore
    yield raw, 'invalid operation preserves mask and output', setup + '''
        change=out;
        ok=__rt_sigprocmask(99,&set,&out,8)==-1 && errno==EINVAL && !memcmp(&out,&change,8) &&
           !__rt_sigprocmask(0,NULL,&out,8) && sigismember64(&out,SIGUSR1)==1;''' + restore
    for size in (0, 4, 7, 9, 16):
        for name, call in [(raw, '__rt_sigprocmask(SIG_BLOCK,&set,&out,'),
                           ('__rt_sigtimedwait', '__rt_sigtimedwait(&set,NULL,&zero,'),
                           ('__rt_sigsuspend', '__rt_sigsuspend(&set,')]:
            yield name, f'invalid set size {size}', setup + f'''\n            ok={call}{size})==-1 && errno==EINVAL;''' + restore
    for size in (0, 1, 2, 4, 5, 7, 8, 9, 16):
        yield '__rt_sigpending', f'copy {size} bytes with guard', setup + f'''
            if (raise(SIGUSR1) || raise(SIGRTMIN) || sigpending64(&change)) return 74;
            sigset64_t expected=out;
            if ({size}<=8) memcpy(&expected,&change,{min(size, 8)});
            errno=57; int rc=__rt_sigpending(&out,{size});
            ok=rc=={0 if size <= 8 else -1} && errno=={'57' if size <= 8 else 'EINVAL'} &&
               !memcmp(&out,&expected,sizeof out);
            if (sigtimedwait64(&set,NULL,&zero)!=SIGUSR1 || sigtimedwait64(&set,NULL,&zero)!=SIGRTMIN) return 75;''' + restore
    yield '__rt_sigpending', 'null output', setup + '''
        ok=__rt_sigpending(NULL,8)==-1 && errno==EFAULT;''' + restore
    for sig in ('SIGUSR1', 'SIGRTMIN'):
        yield '__rt_sigtimedwait', 'sender metadata for ' + sig, setup + f'''
            siginfo_t info;
            if (raise({sig})) return 76;
            errno=57;
            ok=__rt_sigtimedwait(&set,&info,&zero,8)=={sig} && errno==57 &&
               info.si_signo=={sig} && info.si_code==SI_TKILL && info.si_pid==getpid() &&
               info.si_uid==getuid() && __rt_sigtimedwait(&set,NULL,&zero,8)==-1 && errno==EAGAIN;''' + restore
    yield '__rt_sigtimedwait', 'coalescing and realtime queue', setup + '''
        if (raise(SIGUSR1) || raise(SIGUSR1) || raise(SIGRTMIN) || raise(SIGRTMIN)) return 77;
        ok=__rt_sigtimedwait(&set,NULL,&zero,8)==SIGUSR1 &&
           __rt_sigtimedwait(&set,NULL,&zero,8)==SIGRTMIN &&
           __rt_sigtimedwait(&set,NULL,&zero,8)==SIGRTMIN &&
           __rt_sigtimedwait(&set,NULL,&zero,8)==-1 && errno==EAGAIN;''' + restore
    for seconds, nanos in [(0, -1), (0, 1000000000), (-1, 0)]:
        yield '__rt_sigtimedwait', f'invalid timeout {seconds}, {nanos}', setup + f'''
            struct timespec bad={{{seconds},{nanos}}};
            ok=__rt_sigtimedwait(&set,NULL,&bad,8)==-1 && errno==EINVAL;''' + restore
    yield '__rt_sigsuspend', 'unblock a pending signal and restore caller mask', setup + '''
        hits=0;
        if (signal(SIGUSR1,caught)==SIG_ERR || raise(SIGUSR1) || hits || sigemptyset64(&change)) return 78;
        ok=__rt_sigsuspend(&change,8)==-1 && errno==EINTR && hits==1 &&
           !__rt_sigprocmask(0,NULL,&out,8) && sigismember64(&out,SIGUSR1)==1;
        if (signal(SIGUSR1,SIG_DFL)==SIG_ERR) return 79;''' + restore
