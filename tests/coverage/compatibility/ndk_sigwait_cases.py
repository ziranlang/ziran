"""Blocked standard signals coalesce. Real-time signals remain separately readable."""

import ndk_poll_cases as poll


def declarations():
    yield '#include <sys/signalfd.h>'
    yield '#ifdef __ANDROID__\n#pragma clang diagnostic ignored "-Wdeprecated-declarations"\n#endif'


def checks():
    for wide in (False, True):
        suffix = '64' if wide else ''
        setup = f'''sigset{suffix}_t mask, prior, pending;
            if(sigemptyset{suffix}(&mask) || sigaddset{suffix}(&mask,SIGUSR1) || sigaddset{suffix}(&mask,SIGUSR2) ||
               sigprocmask{suffix}(SIG_BLOCK,&mask,&prior)) return 75;'''
        finish = f'if(sigprocmask{suffix}(SIG_SETMASK,&prior,NULL)) return 76;'
        for op in ('sigwait', 'sigwaitinfo', 'sigtimedwait'):
            name = op + suffix
            if op == 'sigwait':
                def take(number):
                    return f'(!{name}(&mask,&v) && v=={number})'
            else:
                arg = ',&zero' if op == 'sigtimedwait' else ''

                def take(number):
                    return f'''({name}(&mask,&info{arg})=={number} && info.si_signo=={number} && info.si_errno==0 &&
                              info.si_code==SI_TKILL && info.si_pid==getpid() && info.si_uid==getuid())'''
            local = 'struct timespec zero={0,0}; siginfo_t info={0}; int v=-1;'
            yield name, 'lowest number first and standard coalescing', setup + local + f'''
                if(raise(SIGUSR2) || raise(SIGUSR1) || raise(SIGUSR1)) return 77;
                errno=EDOM;
                ok={take('SIGUSR1')} && errno==EDOM && !sigpending{suffix}(&pending) &&
                   !sigismember{suffix}(&pending,SIGUSR1) && sigismember{suffix}(&pending,SIGUSR2)==1 &&
                   {take('SIGUSR2')} && !sigpending{suffix}(&pending) && !sigismember{suffix}(&pending,SIGUSR2);''' + finish
            if wide:
                yield name, 'two queued real-time signals', setup + local + f'''
                    if(sigaddset64(&mask,SIGRTMIN) || sigprocmask64(SIG_BLOCK,&mask,NULL) ||
                       raise(SIGRTMIN) || raise(SIGRTMIN)) return 78;
                    ok={take('SIGRTMIN')} && !sigpending64(&pending) && sigismember64(&pending,SIGRTMIN)==1 &&
                       {take('SIGRTMIN')} && !sigpending64(&pending) && !sigismember64(&pending,SIGRTMIN);''' + finish
            if op == 'sigtimedwait':
                yield name, 'unselected pending signal survives timeout', setup + f'''
                    struct timespec t={{0,1000000}},start;
                    if(raise(SIGUSR2) || sigdelset{suffix}(&mask,SIGUSR2) || clock_gettime(CLOCK_MONOTONIC,&start)) return 79;
                    ok={name}(&mask,NULL,&t)==-1 && errno==EAGAIN && waited(&start,1000000) &&
                       !sigpending{suffix}(&pending) && sigismember{suffix}(&pending,SIGUSR2)==1 &&
                       !sigaddset{suffix}(&mask,SIGUSR2) && {name}(&mask,NULL,&t)==SIGUSR2;''' + finish
                for interval, error in [('0,0', 'EAGAIN'), ('0,-1', 'EINVAL'), ('-1,1', 'EINVAL'), ('0,1000000000', 'EINVAL')]:
                    yield name, 'empty set ' + interval, setup + f'''
                        struct timespec t={{{interval}}}; ok={name}(&mask,NULL,&t)==-1 && errno=={error};''' + finish
        name = 'sigsuspend' + suffix
        yield name, 'pending signal interrupts and restores mask', poll.mask_setup(wide) + poll.interrupted(name + '(&mask)')
        name = 'signalfd' + suffix
        create = f'int fd={name}(-1,&mask,SFD_NONBLOCK|SFD_CLOEXEC); if(fd<0) return 80;'
        yield name, 'flags, empty, short buffer, ordered records and coalescing', setup + create + f'''
            struct signalfd_siginfo info[2]; struct pollfd item={{fd,POLLIN,0}};
            ok=sizeof(info[0])==128 && fcntl(fd,F_GETFD)==FD_CLOEXEC && (fcntl(fd,F_GETFL)&O_NONBLOCK) &&
               read(fd,info,sizeof info)==-1 && errno==EAGAIN && !poll(&item,1,0) &&
               !raise(SIGUSR2) && !raise(SIGUSR1) && !raise(SIGUSR1) && poll(&item,1,0)==1 && item.revents==POLLIN &&
               read(fd,info,127)==-1 && errno==EINVAL && read(fd,info,sizeof info)==256 &&
               info[0].ssi_signo==SIGUSR1 && info[1].ssi_signo==SIGUSR2 && info[0].ssi_code==SI_TKILL &&
               info[1].ssi_pid==getpid() && info[0].ssi_uid==getuid() && !poll(&item,1,0);
            if(close(fd)) return 81;''' + finish
        yield name, 'change mask through alias while signal pending', setup + create + f'''
            int alias=dup(fd); struct signalfd_siginfo info;
            if(alias<0 || sigdelset{suffix}(&mask,SIGUSR2) || {name}(alias,&mask,0)!=alias || raise(SIGUSR2)) return 82;
            ok=read(fd,&info,sizeof info)==-1 && errno==EAGAIN && !sigaddset{suffix}(&mask,SIGUSR2) &&
               {name}(fd,&mask,0)==fd && read(alias,&info,sizeof info)==128 && info.ssi_signo==SIGUSR2;
            if(close(alias) || close(fd)) return 83;''' + finish
        yield name, 'invalid flags and wrong descriptor type', setup + f'''
            int counter=eventfd(0,EFD_NONBLOCK); if(counter<0) return 84;
            ok={name}(-1,&mask,O_APPEND)==-1 && errno==EINVAL && {name}(counter,&mask,0)==-1 && errno==EINVAL;
            if(close(counter)) return 85;''' + finish
    yield 'sigpause', 'unblock one pending signal and restore mask', poll.interrupted('sigpause(SIGUSR1)')
