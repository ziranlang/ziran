"""Only send to this process or the calling thread. Restore masks and handlers."""


def declarations():
    return ('#include <pthread.h>', '#include <signal.h>', '#include <sys/signalfd.h>',
            '#include <unistd.h>', '''
static volatile sig_atomic_t hits;
static void capture(int sig) { hits+=sig; }
static int consumed(const sigset64_t *set) {
    sigset64_t pending;
    if(sigpending64(&pending))return 0;
    return !sigismember64(&pending,SIGUSR1) && !sigismember64(&pending,SIGRTMIN)
        && sigismember64(set,SIGUSR1) && sigismember64(set,SIGRTMIN);
}''')


START = '''
    sigset64_t mask,prior;
    if(sigemptyset64(&mask) || sigaddset64(&mask,SIGUSR1) || sigaddset64(&mask,SIGRTMIN) ||
       sigprocmask64(SIG_BLOCK,&mask,&prior))return 85;
    void (*user)(int)=signal(SIGUSR1,capture);
    void (*rt)(int)=signal(SIGRTMIN,capture);
    if(user==SIG_ERR || rt==SIG_ERR)return 86;
    int fd=signalfd64(-1,&mask,SFD_NONBLOCK|SFD_CLOEXEC);
    if(fd<0)return 87;
    pid_t p=getpid(),t=gettid(); pthread_t self=pthread_self();
    if(p<=0 || t<=0)return 90;
    union sigval v={0}; v.sival_int=173;
    struct signalfd_siginfo info[3]; struct timespec zero={0,0}; siginfo_t si;
    hits=0;errno=53;'''
END = '''
    if(close(fd) || sigprocmask64(SIG_SETMASK,&prior,NULL) ||
       signal(SIGUSR1,user)==SIG_ERR || signal(SIGRTMIN,rt)==SIG_ERR)return 88;'''


def checks():
    for name, args, code in (
            ('kill', 'p,{}', 'SI_USER'), ('tgkill', 'p,t,{}', 'SI_TKILL'),
            ('pthread_kill', 'self,{}', 'SI_TKILL'), ('sigqueue', 'p,{},v', 'SI_QUEUE'),
            ('pthread_sigqueue', 'self,{},v', 'SI_QUEUE')):
        def call(sig):
            return f'{name}({args.format(sig)})'
        queued = code == 'SI_QUEUE'
        value = 173 if queued else 0
        yield name, 'zero checks the current target without delivery', START + f'''
            ok=!{call(0)} && errno==53 && !hits && consumed(&mask) &&
               read(fd,info,sizeof info)==-1 && errno==EAGAIN;''' + END
        for sig in (-1, 65):
            error = 'EINVAL && errno==53' if name.startswith('pthread_') else '-1 && errno==EINVAL'
            yield name, 'invalid signal ' + str(sig), START + f'''
                ok={call(sig)}=={error} && !hits && consumed(&mask);''' + END
        yield name, 'unblocked handler and restored delivery mask', START + f'''
            if(sigprocmask64(SIG_UNBLOCK,&mask,NULL))return 89;
            errno=53;
            ok=!{call('SIGUSR1')} && errno==53 && hits==SIGUSR1 &&
               !{call('SIGUSR1')} && hits==2*SIGUSR1 && consumed(&mask);''' + END
        yield name, 'standard signals retain first pending value', START + f'''
            int first={call('SIGUSR1')}; v.sival_int=91;
            ok=!first && !{call('SIGUSR1')} && !hits &&
               read(fd,info,sizeof info)==sizeof info[0] && info[0].ssi_signo==SIGUSR1 &&
               info[0].ssi_code=={code} && info[0].ssi_int=={value} && info[0].ssi_errno==0 &&
               info[0].ssi_pid==p && info[0].ssi_uid==getuid() && consumed(&mask);''' + END
        yield name, 'real time delivery in order across two consumers', START + f'''
            int first={call('SIGRTMIN')}; v.sival_int=-444;
            int second={call('SIGRTMIN')}; v.sival_int=71;
            ok=!first && !second && !{call('SIGRTMIN')} && !hits &&
               sigtimedwait64(&mask,&si,&zero)==SIGRTMIN && si.si_code=={code} && si.si_pid==p &&
               si.si_uid==getuid() && si.si_signo==SIGRTMIN && si.si_errno==0 &&
               si.si_value.sival_int=={value} && read(fd,info,sizeof info)==2*sizeof info[0] &&
               info[0].ssi_signo==SIGRTMIN && info[0].ssi_code=={code} && info[0].ssi_int=={-444 if queued else 0} &&
               info[1].ssi_signo==SIGRTMIN && info[1].ssi_code=={code} && info[1].ssi_int=={71 if queued else 0} &&
               consumed(&mask);''' + END
        yield name, 'discard pending delivery on ignore', START + f'''
            ok=!{call('SIGUSR1')} && signal(SIGUSR1,SIG_IGN)!=SIG_ERR && consumed(&mask) &&
               read(fd,info,sizeof info)==-1 && errno==EAGAIN && !hits;''' + END
        if queued:
            yield name, 'sender pointer identity', START + f'''
                int marker=1337; v.sival_ptr=&marker;
                ok=!{call('SIGUSR1')} && sigtimedwait64(&mask,&si,&zero)==SIGUSR1 &&
                    si.si_code==SI_QUEUE && si.si_value.sival_ptr==&marker && !hits && consumed(&mask);''' + END
