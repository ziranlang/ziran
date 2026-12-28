"""Kernel mask sizes, readiness, interruptions and timeout writeback on LP32."""

import ndk_wait_cases


def declarations():
    yield from ndk_wait_cases.declarations()
    for header in ('sys/epoll.h', 'sys/select.h', 'poll.h', 'signal.h'):
        yield f'#include <{header}>'
    yield '''struct wait_args { const sigset64_t *mask; size_t size; };
    #ifdef __ANDROID__
    int __ppoll(struct pollfd *, nfds_t, struct timespec *, const sigset64_t *, size_t);
    int __pselect6(int, fd_set *, fd_set *, fd_set *, struct timespec *, const void *);
    int __epoll_pwait(int, struct epoll_event *, int, int, const sigset64_t *, size_t);
    #endif
    static volatile sig_atomic_t delivered;
    static void catch_wait(int sig) { delivered=sig; }'''


def checks():
    setup = '''
        sigset64_t mask; if (sigemptyset64(&mask)) return 70;
        struct timespec t={0,0}; struct wait_args args={&mask,8}; errno=0;'''
    ep = '''
        int ep=epoll_create1(0); struct epoll_event out;
        if (ep<0) return 71;'''
    end = ' if (close(ep)) return 72;'
    for name, call in [('__ppoll', '__ppoll(NULL,0,&t,args.mask,args.size)'),
                       ('__pselect6', '__pselect6(0,NULL,NULL,NULL,&t,&args)'),
                       ('__epoll_pwait', '__epoll_pwait(ep,&out,1,ms,args.mask,args.size)')]:
        before = setup + (ep + ' int ms=0;' if name == '__epoll_pwait' else '')
        after = end if name == '__epoll_pwait' else ''
        for size in (0, 4, 7, 9, 16):
            yield name, f'invalid mask size {size}', before + f' args.size={size}; ok={call}==-1 && errno==EINVAL;' + after
        yield name, 'null mask ignores size', before + f' args.mask=NULL; args.size=1; ok={call}==0;' + after
        yield name, 'empty wait', before + f' ok={call}==0;' + after
        wait = 'ms=100;' if name == '__epoll_pwait' else 't.tv_nsec=100000000;'
        yield name, 'pending signal interrupts wait and mask is restored', before + wait + '''
            sigset64_t blocked, old, current; delivered=0;
            void (*prev)(int)=signal(SIGUSR1,catch_wait);
            if (prev==SIG_ERR || sigemptyset64(&blocked) || sigaddset64(&blocked,SIGUSR1) ||
                sigprocmask64(SIG_BLOCK,&blocked,&old) || raise(SIGUSR1) || delivered) return 73;
            errno=0;
            ok=''' + call + '''==-1 && errno==EINTR && delivered==SIGUSR1 &&
               !sigprocmask64(0,NULL,&current) && sigismember64(&current,SIGUSR1)==1;
            if (sigprocmask64(SIG_SETMASK,&old,NULL) || signal(SIGUSR1,prev)==SIG_ERR) return 74;''' + after
        if name != '__epoll_pwait':
            for sec, ns in [(-1, 0), (0, -1), (0, 1000000000)]:
                yield name, f'invalid timeout {sec} {ns}', before + f'''
                    t.tv_sec={sec}; t.tv_nsec={ns}; ok={call}==-1 && errno==EINVAL &&
                    t.tv_sec=={sec} && t.tv_nsec=={ns};'''
            yield name, 'expired timeout written back', before + f'''
                struct timespec start; if (clock_gettime(CLOCK_MONOTONIC,&start)) return 79;
                t.tv_nsec=1000000; ok={call}==0 && !t.tv_sec && !t.tv_nsec && waited(&start,1000000);'''
    ready = setup + '''
        int f[2]; if (pipe(f) || write(f[1],"a",1)!=1) return 75;
        t.tv_sec=2;'''
    cleanup = ' if (close(f[0]) || close(f[1])) return 76;'
    yield '__ppoll', 'read write and ignored descriptors', ready + '''
        struct pollfd items[3]={{f[0],POLLIN,0},{f[1],POLLOUT,0},{-1,POLLIN,123}};
        ok=__ppoll(items,3,&t,&mask,8)==2 && items[0].revents==POLLIN && items[1].revents==POLLOUT &&
           !items[2].revents && t.tv_sec>=0 && t.tv_sec<2 && t.tv_nsec>=0 && t.tv_nsec<1000000000;''' + cleanup
    yield '__ppoll', 'closed descriptor', setup + '''
        int f[2]; if (pipe(f) || close(f[0]) || close(f[1])) return 77;
        struct pollfd item={f[0],POLLIN,0}; ok=__ppoll(&item,1,&t,NULL,0)==1 && item.revents==POLLNVAL;'''
    yield '__pselect6', 'returned descriptor sets and remaining time', ready + '''
        fd_set r,w; FD_ZERO(&r); FD_ZERO(&w); FD_SET(f[0],&r); FD_SET(f[1],&r); FD_SET(f[1],&w);
        int n=(f[0]>f[1]?f[0]:f[1])+1;
        ok=__pselect6(n,&r,&w,NULL,&t,&args)==2 && FD_ISSET(f[0],&r) && !FD_ISSET(f[1],&r) &&
           FD_ISSET(f[1],&w) && t.tv_sec>=0 && t.tv_sec<2 && t.tv_nsec>=0 && t.tv_nsec<1000000000;''' + cleanup
    yield '__pselect6', 'negative count', setup + ' ok=__pselect6(-1,NULL,NULL,NULL,&t,NULL)==-1 && errno==EINVAL;'
    yield '__epoll_pwait', 'one shot event data', ready + ep + '''
        struct epoll_event event; event.events=EPOLLIN|EPOLLONESHOT; event.data.u64=0x123456789LL;
        if (epoll_ctl(ep,EPOLL_CTL_ADD,f[0],&event)) return 78;
        ok=__epoll_pwait(ep,&out,1,0,&mask,8)==1 && out.events==EPOLLIN && out.data.u64==event.data.u64 &&
           !__epoll_pwait(ep,&out,1,0,NULL,0);''' + end + cleanup
    yield '__epoll_pwait', 'zero capacity', setup + ep + '''
        ok=__epoll_pwait(ep,&out,0,0,&mask,8)==-1 && errno==EINVAL;''' + end
    yield '__epoll_pwait', 'bad descriptor', setup + '''
        struct epoll_event out; ok=__epoll_pwait(-1,&out,1,0,&mask,8)==-1 && errno==EBADF;'''
