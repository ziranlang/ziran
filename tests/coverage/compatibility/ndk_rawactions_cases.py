"""Check the mask width and error behavior of Bionic signal syscalls."""


def declarations():
    yield '#include <signal.h>'
    yield '''#ifdef __ANDROID__
    int __sigaction(int, const struct sigaction *, struct sigaction *);
    int __rt_sigaction(int, const struct sigaction64 *, struct sigaction64 *, size_t);
    #endif'''


def checks():
    for name, suffix, size in [('__sigaction', '', ''), ('__rt_sigaction', '64', ',8')]:
        action = 'struct sigaction' + suffix
        for sig in ['SIGUSR1', 'SIGUSR2', '64']:
            yield name, 'ignore, query and restore ' + sig, f'''
                {action} before={{0}}, set={{0}}, out={{0}}, prior={{0}};
                set.sa_handler=SIG_IGN; set.sa_flags=SA_RESTART;
                if(sigemptyset{suffix}(&set.sa_mask) || sigaddset{suffix}(&set.sa_mask,SIGUSR2)) return 21;
                errno=EDOM;
                ok=!{name}({sig},&set,&before{size}) && errno==EDOM &&
                   !{name}({sig},NULL,&out{size}) && out.sa_handler==SIG_IGN &&
                   (out.sa_flags&SA_RESTART) && sigismember{suffix}(&out.sa_mask,SIGUSR2)==1 &&
                   !{name}({sig},&before,&prior{size}) && prior.sa_handler==SIG_IGN &&
                   !{name}({sig},NULL,&out{size}) && out.sa_handler==before.sa_handler;'''
        for bit in ([1,9,19,31,32,33,41,42,64] if suffix else [1,9,19,31,32]):
            yield name, f'kernel mask signal {bit}', f'''
                {action} set={{0}}, out={{0}}, before={{0}};
                set.sa_handler=SIG_IGN;
                if(sigemptyset{suffix}(&set.sa_mask) || sigaddset{suffix}(&set.sa_mask,{bit})) return 22;
                ok=!{name}(SIGUSR1,&set,&before{size}) && !{name}(SIGUSR1,NULL,&out{size}) &&
                   sigismember{suffix}(&out.sa_mask,{bit})=={int(bit not in (9,19))} &&
                   sigismember{suffix}(&set.sa_mask,{bit})==1 && !{name}(SIGUSR1,&before,NULL{size});'''
        for sig in ['0', '-1', 'SIGKILL', 'SIGSTOP', '65']:
            yield name, 'reject action ' + sig, f'''
                {action} set={{0}}, out={{0}};
                set.sa_handler=SIG_IGN; out.sa_flags=123; errno=EDOM;
                ok={name}({sig},&set,&out{size})==-1 && errno==EINVAL && out.sa_flags==123;'''
    for length in [0, 4, 7, 9, 16]:
        yield '__rt_sigaction', f'invalid mask size {length}', f'''
            struct sigaction64 out={{0}}; out.sa_flags=123; errno=EDOM;
            ok=__rt_sigaction(SIGUSR1,NULL,&out,{length})==-1 && errno==EINVAL && out.sa_flags==123;'''
    for bit in (33, 41, 64):
        yield '__sigaction', f'legacy replacement clears high mask bit {bit}', f'''
            struct sigaction64 wide={{0}}, before={{0}}, out={{0}};
            struct sigaction narrow={{0}}, prior={{0}};
            wide.sa_handler=SIG_IGN; wide.sa_flags=SA_RESTART;
            if(sigemptyset64(&wide.sa_mask) || sigaddset64(&wide.sa_mask,{bit}) ||
               sigaddset64(&wide.sa_mask,32) || __rt_sigaction(SIGUSR1,&wide,&before,8))return 23;
            narrow.sa_handler=SIG_DFL;
            if(sigemptyset(&narrow.sa_mask) || sigaddset(&narrow.sa_mask,SIGUSR2))return 24;
            ok=!__sigaction(SIGUSR1,&narrow,&prior) && prior.sa_handler==SIG_IGN &&
               (prior.sa_flags&SA_RESTART) && sigismember(&prior.sa_mask,32)==1 &&
               !__rt_sigaction(SIGUSR1,NULL,&out,8) && out.sa_handler==SIG_DFL &&
               !(out.sa_flags&SA_RESTART) && sigismember64(&out.sa_mask,SIGUSR2)==1 &&
               !sigismember64(&out.sa_mask,32) && !sigismember64(&out.sa_mask,{bit});
            if(__rt_sigaction(SIGUSR1,&before,NULL,8))return 25;'''
    yield '__rt_sigaction', 'invalid setter preserves disposition and mask', '''
        struct sigaction64 set={0}, before={0}, rejected={0}, after={0};
        set.sa_handler=SIG_IGN; rejected.sa_handler=SIG_DFL;
        if(sigemptyset64(&set.sa_mask) || sigaddset64(&set.sa_mask,64) ||
           __rt_sigaction(SIGUSR1,&set,&before,8))return 26;
        errno=EDOM;
        ok=__rt_sigaction(SIGUSR1,&rejected,NULL,4)==-1 && errno==EINVAL &&
           !__rt_sigaction(SIGUSR1,NULL,&after,8) && after.sa_handler==SIG_IGN &&
           sigismember64(&after.sa_mask,64)==1;
        if(__rt_sigaction(SIGUSR1,&before,NULL,8))return 27;'''
