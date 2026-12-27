"""Poll and select readiness, signal-mask swaps and checked buffer capacities."""


def declarations():
    yield '#include <poll.h>'
    yield '#include <sys/select.h>'
    yield '#include <sys/time.h>'
    yield '#include <sys/eventfd.h>'
    yield '#include <signal.h>'
    yield '''#ifdef __ANDROID__
extern int __poll_chk(struct pollfd *,nfds_t,int,size_t);
extern int __ppoll_chk(struct pollfd *,nfds_t,const struct timespec *,const sigset_t *,size_t);
extern int __ppoll64_chk(struct pollfd *,nfds_t,const struct timespec *,const sigset64_t *,size_t);
#endif'''
    yield '''static volatile sig_atomic_t delivered;
        static void receive_usr1(int n) { delivered=n; }'''


def interrupted(wait):
    return '''
        sigset_t old, block, after; sigemptyset(&block); sigaddset(&block,SIGUSR1);
        void (*prev)(int)=signal(SIGUSR1,receive_usr1); delivered=0;
        if(prev==SIG_ERR || sigprocmask(SIG_BLOCK,&block,&old) || raise(SIGUSR1) || delivered) return 49;
        errno=0;
        ok=''' + wait + '''==-1 && errno==EINTR && delivered==SIGUSR1 &&
           !sigprocmask(SIG_SETMASK,NULL,&after) && sigismember(&after,SIGUSR1)==1;
        if(sigprocmask(SIG_SETMASK,&old,NULL) || signal(SIGUSR1,prev)==SIG_ERR) return 50;'''


def mask_setup(wide=False):
    suffix = '64' if wide else ''
    return f'''sigset{suffix}_t mask; sigemptyset{suffix}(&mask);
               struct timespec zero={{0,0}}, bad={{0,1000000000}}, timeout={{0,20000000}};'''


def invalid_calls():
    for op in ('poll', 'ppoll', 'ppoll64'):
        args = '0' if op == 'poll' else 'NULL,NULL'
        yield f'struct pollfd items[2]={{{{.fd=-1}},{{.fd=-1}}}}; __{op}_chk(items,2,{args},sizeof(items)-1)'


def checks():
    for op in ('poll', 'ppoll', 'ppoll64'):
        setup = mask_setup(op.endswith('64'))
        for checked in (False, True):
            name = f'__{op}_chk' if checked else op

            def wait(n=1, timeout='zero'):
                time = '0' if op == 'poll' else f'&{timeout},&mask'
                capacity = ',sizeof(items)' if checked else ''
                return f'{name}(items,{n},{time}{capacity})'

            yield name, 'ignored, invalid, repeated and writable entries', setup + f'''
                int fd=eventfd(0,EFD_NONBLOCK); int stale=dup(fd);
                if(fd<0 || stale<0 || close(stale)) return 34;
                struct pollfd items[5]={{{{-1,POLLIN,99}},{{stale,0,99}},{{fd,POLLIN,99}},
                                        {{fd,POLLOUT,99}},{{fd,POLLIN|POLLOUT,99}}}};
                ok={wait(5)}==3 && !items[0].revents && items[1].revents==POLLNVAL &&
                   !items[2].revents && items[3].revents==POLLOUT && items[4].revents==POLLOUT;
                if(close(fd)) return 35;'''
            yield name, 'counter readable and writable transitions', setup + f'''
                int fd=eventfd(0,EFD_NONBLOCK); eventfd_t v; if(fd<0) return 36;
                struct pollfd items[1]={{{{fd,POLLIN|POLLOUT,99}}}};
                ok=!eventfd_write(fd,3) && {wait()}==1 && items[0].revents==(POLLIN|POLLOUT) &&
                   !eventfd_read(fd,&v) && !eventfd_write(fd,UINT64_MAX-1) && {wait()}==1 &&
                   items[0].revents==POLLIN && !eventfd_read(fd,&v) && {wait()}==1 && items[0].revents==POLLOUT;
                if(close(fd)) return 37;'''
            yield name, 'unrequested hangup and unread data', setup + f'''
                int p[2]; if(pipe(p)) return 38; char b;
                struct pollfd items[1]={{{{p[0],POLLIN,99}}}};
                ok=!{wait()} && !items[0].revents && write(p[1],"x",1)==1 && !close(p[1]) &&
                   {wait()}==1 && items[0].revents==(POLLIN|POLLHUP) && read(p[0],&b,1)==1 &&
                   {wait()}==1 && items[0].revents==POLLHUP;
                if(close(p[0])) return 39;'''
            yield name, 'reader closed and no events requested', setup + f'''
                int p[2]; if(pipe(p) || close(p[0])) return 40;
                struct pollfd items[1]={{{{p[1],0,99}}}};
                ok={wait()}==1 && items[0].revents==POLLERR;
                if(close(p[1])) return 41;'''
            yield name, 'zero count leaves storage alone', setup + f'''
                struct pollfd items[1]={{{{-1,0,99}}}}; ok=!{wait(0)} && items[0].revents==99;'''
            if op != 'poll':
                yield name, 'invalid timeout', setup + f'''
                    struct pollfd items[1]={{{{-1,0,99}}}};
                    ok={wait(1,'bad')}==-1 && errno==EINVAL;'''
                yield name, 'pending signal interrupts wait, previous mask restored', (
                    setup + 'struct pollfd items[1]={{-1,0,99}};' + interrupted(wait(1, 'timeout')))
    for name in ('select', 'pselect', 'pselect64'):
        basic = name == 'select'
        setup = 'struct timeval zero={0,0},bad={-1,0};' if basic else mask_setup(name.endswith('64'))

        def select(count, timeout='zero'):
            mask = '' if basic else ',&mask'
            return f'{name}({count},&r,&w,&e,&{timeout}{mask})'

        setup += 'fd_set r,w,e; FD_ZERO(&r); FD_ZERO(&w); FD_ZERO(&e);'
        yield name, 'count ready bits, clear other sets and preserve timeout', setup + f'''
            int fd=eventfd(3,EFD_NONBLOCK); if(fd<0) return 42;
            FD_SET(fd,&r); FD_SET(fd,&w); FD_SET(fd,&e);
            ok={select('fd+1')}==2 && FD_ISSET(fd,&r) && FD_ISSET(fd,&w) && !FD_ISSET(fd,&e) && !zero.tv_sec;
            if(close(fd)) return 43;'''
        yield name, 'filter empty pipe, reader ready at EOF', setup + f'''
            int p[2]; if(pipe(p)) return 44;
            FD_SET(p[0],&r); FD_SET(p[1],&w);
            ok={select('p[1]+1')}==1 && !FD_ISSET(p[0],&r) && FD_ISSET(p[1],&w);
            FD_ZERO(&w); FD_SET(p[0],&r); if(close(p[1])) return 45;
            ok=ok && {select('p[0]+1')}==1 && FD_ISSET(p[0],&r);
            if(close(p[0])) return 46;'''
        yield name, 'closed descriptor', setup + f'''
            int fd=eventfd(0,0); if(fd<0 || close(fd)) return 47;
            FD_SET(fd,&r); ok={select('fd+1')}==-1 && errno==EBADF;'''
        yield name, 'negative descriptor count', setup + f'ok={select(-1)}==-1 && errno==EINVAL;'
        yield name, 'invalid timeout', setup + f'ok={select(0,"bad")}==-1 && errno==EINVAL;'
        if not basic:
            yield name, 'pending signal interrupts wait, previous mask restored', setup + interrupted(select(0, 'timeout'))
