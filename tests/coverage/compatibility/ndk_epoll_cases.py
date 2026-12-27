"""Bionic epoll registration, readiness, alias lifetime and event delivery."""

import ndk_poll_cases as poll


def declarations():
    yield '#include <sys/epoll.h>'


def checks():
    for name, call, flags in [('epoll_create', 'epoll_create(2)', 0),
                              ('epoll_create1', 'epoll_create1(EPOLL_CLOEXEC)', 'FD_CLOEXEC')]:
        yield name, 'empty queue, flags and close', f'''
            int ep={call}; struct epoll_event out;
            ok=ep>=0 && fcntl(ep,F_GETFD)=={flags} && !epoll_wait(ep,&out,1,0) && !close(ep);'''
        for arg in (('-1', '0') if name == 'epoll_create' else ('-1', 'O_NONBLOCK')):
            yield name, 'invalid size or flags ' + arg, f'ok={name}({arg})==-1 && errno==EINVAL;'
    start = '''
        int ep=epoll_create1(0), fd=eventfd(0,EFD_NONBLOCK);
        if(ep<0 || fd<0) return 51;
        struct epoll_event ev={0}, out[2]={0}; ev.events=EPOLLIN; ev.data.u64=0x12345678abcdef01ULL;'''
    finish = 'if(close(fd) || close(ep)) return 52;'
    for mode, op, error in [('absent modify', 'EPOLL_CTL_MOD', 'ENOENT'), ('absent delete', 'EPOLL_CTL_DEL', 'ENOENT'),
                            ('unknown operation', '17', 'EINVAL')]:
        yield 'epoll_ctl', mode, start + f'ok=epoll_ctl(ep,{op},fd,&ev)==-1 && errno=={error};' + finish
    yield 'epoll_ctl', 'invalid, wrong kind and self', start + '''
        ok=epoll_ctl(-1,EPOLL_CTL_ADD,fd,&ev)==-1 && errno==EBADF &&
           epoll_ctl(ep,EPOLL_CTL_ADD,-1,&ev)==-1 && errno==EBADF &&
           epoll_ctl(fd,EPOLL_CTL_ADD,ep,&ev)==-1 && errno==EINVAL &&
           epoll_ctl(ep,EPOLL_CTL_ADD,ep,&ev)==-1 && errno==EINVAL;''' + finish
    yield 'epoll_ctl', 'regular files cannot be registered', start + '''
        int disk=open("local",O_RDWR|O_CREAT|O_EXCL,0600); if(disk<0 || unlink("local")) return 53;
        ok=epoll_ctl(ep,EPOLL_CTL_ADD,disk,&ev)==-1 && errno==EPERM;
        if(close(disk)) return 54;''' + finish
    yield 'epoll_ctl', 'duplicate registration, modify payload, remove without event', start + '''
        int alias=dup(ep); if(alias<0 || epoll_ctl(ep,EPOLL_CTL_ADD,fd,&ev)) return 55;
        ok=epoll_ctl(alias,EPOLL_CTL_ADD,fd,&ev)==-1 && errno==EEXIST;
        ev.events=EPOLLOUT; ev.data.u64=0xfedcba9876543210ULL;
        ok=ok && !epoll_ctl(alias,EPOLL_CTL_MOD,fd,&ev) && epoll_wait(ep,out,1,0)==1 &&
           out[0].events==EPOLLOUT && out[0].data.u64==ev.data.u64 &&
           !epoll_ctl(ep,EPOLL_CTL_DEL,fd,NULL) && !epoll_wait(alias,out,1,0);
        if(close(alias)) return 56;''' + finish
    yield 'epoll_ctl', 'number reuse preserves old watch until final reference closes', start + '''
        int alias=dup(fd); if(alias<0 || epoll_ctl(ep,EPOLL_CTL_ADD,fd,&ev) || close(fd)) return 57;
        int next=eventfd(0,EFD_NONBLOCK); if(next!=fd) return 58;
        ok=epoll_ctl(ep,EPOLL_CTL_DEL,next,NULL)==-1 && errno==ENOENT &&
           !eventfd_write(alias,1) && epoll_wait(ep,out,1,0)==1 && out[0].data.u64==ev.data.u64 &&
           !close(alias) && !epoll_wait(ep,out,1,0) && !eventfd_write(next,2) && !epoll_wait(ep,out,1,0);''' + finish
    yield 'epoll_ctl', 'separate registrations for duplicates and round-robin delivery', start + '''
        int alias=dup(fd); if(alias<0 || epoll_ctl(ep,EPOLL_CTL_ADD,fd,&ev)) return 59;
        ev.data.u64=77; if(epoll_ctl(ep,EPOLL_CTL_ADD,alias,&ev) || eventfd_write(fd,42)) return 60;
        ok=epoll_wait(ep,out,1,0)==1 && epoll_wait(ep,out+1,1,0)==1 &&
           ((out[0].data.u64==77 && out[1].data.u64==0x12345678abcdef01ULL) ||
            (out[1].data.u64==77 && out[0].data.u64==0x12345678abcdef01ULL));
        if(close(alias)) return 61;''' + finish
    for name in ('epoll_wait', 'epoll_pwait', 'epoll_pwait64', 'epoll_pwait2', 'epoll_pwait2_64'):
        timespec = 'pwait2' in name
        setup = start + poll.mask_setup(name.endswith('64'))

        def wait(count=1, ready='zero', queue='ep'):
            mask = '' if name == 'epoll_wait' else ',&mask'
            t = '&' + ready if timespec else '20' if ready == 'timeout' else '0'
            return f'{name}({queue},out,{count},{t}{mask})'

        yield name, 'level readiness repeats until the event is drained', setup + f'''
            eventfd_t v=0;
            ok=!epoll_ctl(ep,EPOLL_CTL_ADD,fd,&ev) && !{wait()} && !eventfd_write(fd,2) &&
               {wait()}==1 && out[0].events==EPOLLIN && out[0].data.u64==ev.data.u64 &&
               {wait()}==1 && !eventfd_read(fd,&v) && v==2 && !{wait()};''' + finish
        yield name, 'edge triggered, drain and reassert between waits', setup + f'''
            eventfd_t v=0; ev.events|=EPOLLET;
            ok=!epoll_ctl(ep,EPOLL_CTL_ADD,fd,&ev) && !eventfd_write(fd,9) &&
               {wait()}==1 && out[0].events==EPOLLIN && !{wait()} && !eventfd_read(fd,&v) &&
               !eventfd_write(fd,v) && {wait()}==1 && !{wait()};''' + finish
        yield name, 'one shot, explicit rearm and data replacement', setup + f'''
            ev.events|=EPOLLONESHOT;
            ok=!epoll_ctl(ep,EPOLL_CTL_ADD,fd,&ev) && !eventfd_write(fd,1) &&
               {wait()}==1 && out[0].events==EPOLLIN && !{wait()};
            ev.data.u64=0xdeadbeef;
            ok=ok && !epoll_ctl(ep,EPOLL_CTL_MOD,fd,&ev) && {wait()}==1 &&
               out[0].data.u64==0xdeadbeef && !{wait()};''' + finish
        yield name, 'hangup despite empty interest mask', setup + f'''
            int p[2]; if(pipe(p)) return 62; ev.events=0;
            ok=!epoll_ctl(ep,EPOLL_CTL_ADD,p[0],&ev) && !close(p[1]) &&
               {wait()}==1 && out[0].events==EPOLLHUP && out[0].data.u64==ev.data.u64;
            if(close(p[0])) return 63;''' + finish
        yield name, 'bad queue or zero capacity', setup + f'''
            ok={wait(0)}==-1 && errno==EINVAL && {wait(queue='-1')}==-1 && errno==EBADF &&
               {wait(queue='fd')}==-1 && errno==EINVAL;''' + finish
        if timespec:
            yield name, 'invalid nanoseconds', setup + f'ok={wait(ready="bad")}==-1 && errno==EINVAL;' + finish
        if name != 'epoll_wait':
            yield name, 'pending signal interrupts wait, previous mask restored', (
                setup + poll.interrupted(wait(ready='timeout')) + finish)
