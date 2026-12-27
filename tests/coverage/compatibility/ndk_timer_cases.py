"""Timer descriptor checks use elapsed time and observable readiness."""


def declarations():
    for header in ('stdint.h', 'fcntl.h', 'unistd.h', 'time.h', 'sys/timerfd.h', 'poll.h',
                   'sys/select.h', 'sys/epoll.h', 'sys/eventfd.h'):
        yield f'#include <{header}>'
    yield '''static int empty(const struct timespec *t){return t->tv_sec==0 && t->tv_nsec==0;}
        static int future(const struct timespec *t){return t->tv_sec>=0 && t->tv_sec<=300 &&
            t->tv_nsec>=0 && t->tv_nsec<1000000000 && !empty(t);}'''


def checks():
    for clock in ('CLOCK_MONOTONIC','CLOCK_REALTIME','CLOCK_BOOTTIME'):
        for flags in ('0','TFD_CLOEXEC|TFD_NONBLOCK'):
            enabled = int(flags != '0')
            yield 'timerfd_create', clock+' '+flags, f'''
                int fd=timerfd_create({clock},{flags}); if(fd<0)return 10;
                int status=fcntl(fd,F_GETFL); struct itimerspec t;
                ok=status>=0 && (status&O_ACCMODE)==O_RDWR && !!(status&O_NONBLOCK)=={enabled} &&
                    !!(fcntl(fd,F_GETFD)&FD_CLOEXEC)=={enabled} && !timerfd_gettime(fd,&t) &&
                    empty(&t.it_value) && empty(&t.it_interval) && !close(fd);'''
    for args in ('-1,0','CLOCK_THREAD_CPUTIME_ID,0','CLOCK_MONOTONIC_RAW,0','CLOCK_MONOTONIC,32'):
        yield 'timerfd_create', 'invalid '+args, f'errno=0;ok=timerfd_create({args})==-1 && errno==EINVAL;'
    start = '''int fd=timerfd_create(CLOCK_MONOTONIC,TFD_NONBLOCK); if(fd<0)return 11;
        struct itimerspec t={{0,0},{0,0}},old={{1,2},{3,4}};uint64_t ticks=0;errno=0;'''
    finish = '''if(close(fd))return 12;'''
    for name in ('timerfd_gettime','timerfd_settime'):
        for fd, error in [('-1','EBADF'),('other','EINVAL')]:
            call = f'{name}({fd},&old)' if name=='timerfd_gettime' else f'{name}({fd},0,&t,&old)'
            yield name,'wrong descriptor '+fd, start+f'''
                int other=eventfd(0,0);if(other<0)return 13;
                ok={call}==-1 && errno=={error} && old.it_value.tv_sec==3 && old.it_interval.tv_nsec==2 && !close(other);'''+finish
    for part in ('it_value','it_interval'):
        for field,value in [('tv_nsec',-1), ('tv_nsec',1000000000), ('tv_sec',-1)]:
            yield 'timerfd_settime', f'invalid {part}.{field} {value}',start+f'''
                t.{part}.{field}={value};ok=timerfd_settime(fd,0,&t,&old)==-1 && errno==EINVAL &&
                    old.it_value.tv_sec==3 && !timerfd_gettime(fd,&old) && empty(&old.it_value);'''+finish
    yield 'timerfd_settime', 'invalid flags',start+'''ok=timerfd_settime(fd,32,&t,NULL)==-1 && errno==EINVAL;'''+finish
    yield 'timerfd_gettime', 'disarmed descriptor is not ready', start+'''
        struct pollfd p={fd,POLLIN|POLLOUT,0};ok=!timerfd_gettime(fd,&old) && empty(&old.it_value) &&
            empty(&old.it_interval) && !poll(&p,1,0) && !p.revents && read(fd,&ticks,8)==-1 && errno==EAGAIN;'''+finish
    yield 'timerfd_gettime', 'future value decreases, interval remains exact',start+'''
        t.it_interval.tv_nsec=33333333;t.it_value.tv_sec=300;
        ok=!timerfd_settime(fd,0,&t,NULL) && !timerfd_gettime(fd,&old) && future(&old.it_value) &&
           old.it_interval.tv_nsec==33333333 && !old.it_interval.tv_sec && !timerfd_gettime(fd,&t) &&
           (t.it_value.tv_sec<old.it_value.tv_sec || (t.it_value.tv_sec==old.it_value.tv_sec &&
           t.it_value.tv_nsec<=old.it_value.tv_nsec));'''+finish
    yield 'timerfd_settime', 'replace through duplicate and return previous interval',start+'''
        int alias=dup(fd);t.it_interval.tv_nsec=123;t.it_value.tv_sec=300;
        ok=alias>=0 && !timerfd_settime(alias,0,&t,&old) && empty(&old.it_value) && empty(&old.it_interval) &&
            !timerfd_settime(fd,0,&old,&t) && future(&t.it_value) && t.it_interval.tv_nsec==123 &&
            !timerfd_gettime(alias,&old) && empty(&old.it_value) && empty(&old.it_interval) && !close(alias);'''+finish
    yield 'timerfd_settime', 'past absolute one-shot, short read retains count',start+'''
        struct pollfd p={fd,POLLIN|POLLOUT,0};t.it_value.tv_nsec=1;
        ok=!timerfd_settime(fd,TFD_TIMER_ABSTIME,&t,NULL) && poll(&p,1,500)==1 && p.revents==POLLIN &&
            !timerfd_gettime(fd,&old) && empty(&old.it_value) && read(fd,&ticks,7)==-1 && errno==EINVAL &&
            read(fd,&ticks,8)==8 && ticks==1 && !poll(&p,1,0) && read(fd,&ticks,8)==-1 && errno==EAGAIN;'''+finish
    yield 'timerfd_settime', 'rearm clears unread expiration',start+'''
        struct pollfd p={fd,POLLIN,0};t.it_value.tv_nsec=1;
        ok=!timerfd_settime(fd,TFD_TIMER_ABSTIME,&t,NULL) && poll(&p,1,500)==1;
        t.it_value.tv_sec=300;ok=ok && !timerfd_settime(fd,0,&t,&old) && empty(&old.it_value) &&
            read(fd,&ticks,8)==-1 && errno==EAGAIN && !poll(&p,1,0);'''+finish
    for kind, test in [('poll','struct pollfd p={fd,POLLIN,0};ok=poll(&p,1,500)==1 && p.revents==POLLIN;'),
                       ('select','fd_set s; FD_ZERO(&s); FD_SET(fd,&s); struct timeval tv={0,500000};ok=select(fd+1,&s,NULL,NULL,&tv)==1 && FD_ISSET(fd,&s);'),
                       ('epoll','int ep=epoll_create1(0);struct epoll_event v={0};v.events=EPOLLIN|EPOLLET;v.data.u64=6543;ok=ep>=0 && !epoll_ctl(ep,EPOLL_CTL_ADD,fd,&v) && epoll_wait(ep,&v,1,500)==1 && v.events==EPOLLIN && v.data.u64==6543 && !epoll_wait(ep,&v,1,0) && !close(ep);'),
                       ('blocking read','ok=!fcntl(fd,F_SETFL,0);')]:
        yield 'timerfd_settime','relative deadline via '+kind,start+'''
            t.it_value.tv_nsec=1000000; if(timerfd_settime(fd,0,&t,NULL))return 14;
            '''+test+'''ok=ok && read(fd,&ticks,8)==8 && ticks==1 && !timerfd_gettime(fd,&old) && empty(&old.it_value);'''+finish
    yield 'timerfd_gettime', 'periodic overruns survive gettime',start+'''
        t.it_interval.tv_nsec=1000000;t.it_value.tv_nsec=1000000;struct timespec pause={0,5000000};
        ok=!timerfd_settime(fd,0,&t,NULL) && !nanosleep(&pause,NULL) && !timerfd_gettime(fd,&old) &&
            old.it_interval.tv_nsec==1000000 && !old.it_value.tv_sec && old.it_value.tv_nsec<=1000000 &&
            read(fd,&ticks,8)==8 && ticks>=5;'''+finish
    yield 'timerfd_gettime', 'disarmed timer retains configured interval',start+'''
        t.it_interval.tv_sec=4;t.it_interval.tv_nsec=79;
        ok=!timerfd_settime(fd,0,&t,NULL) && !timerfd_gettime(fd,&old) && empty(&old.it_value) &&
            old.it_interval.tv_sec==4 && old.it_interval.tv_nsec==79 && read(fd,&ticks,8)==-1 && errno==EAGAIN;'''+finish
    yield 'timerfd_settime', 'replace timer using one structure for input and old value',start+'''
        t.it_interval.tv_nsec=123;t.it_value.tv_sec=300;
        ok=!timerfd_settime(fd,0,&t,&t) && empty(&t.it_value) && empty(&t.it_interval) &&
           !timerfd_gettime(fd,&old) && future(&old.it_value) && old.it_interval.tv_nsec==123;'''+finish
    yield 'timerfd_settime', 'poll observes a timer through an epoll descriptor',start+'''
        int ep=epoll_create1(0);struct epoll_event v={0};v.events=EPOLLIN;v.data.u64=89;
        struct pollfd p={ep,POLLIN,0};t.it_value.tv_nsec=1000000;
        ok=ep>=0 && !epoll_ctl(ep,EPOLL_CTL_ADD,fd,&v) && !timerfd_settime(fd,0,&t,NULL) &&
           poll(&p,1,500)==1 && p.revents==POLLIN && epoll_wait(ep,&v,1,0)==1 && v.data.u64==89 &&
           read(fd,&ticks,8)==8 && ticks==1 && !poll(&p,1,0) && !close(ep);'''+finish
    yield 'timerfd_settime', 'poll timeout precedes deadline, ready sibling wins',start+'''
        int sibling=eventfd(0,0);struct pollfd p[2]={{fd,POLLIN,0},{sibling,POLLIN,0}};t.it_value.tv_sec=300;
        ok=sibling>=0 && !timerfd_settime(fd,0,&t,NULL) && !poll(p,2,1) && !p[0].revents && !p[1].revents &&
           !eventfd_write(sibling,1) && poll(p,2,500)==1 && !p[0].revents && p[1].revents==POLLIN && !close(sibling);'''+finish
    for clock in ('CLOCK_REALTIME','CLOCK_BOOTTIME'):
        yield 'timerfd_settime', clock+' past deadline through remaining alias',f'''
            int fd=timerfd_create({clock},TFD_NONBLOCK),alias=dup(fd);struct itimerspec t={{{{0,0}},{{0,1}}}};
            uint64_t ticks=0;struct pollfd p={{alias,POLLIN,0}};
            ok=fd>=0 && alias>=0 && !timerfd_settime(fd,TFD_TIMER_ABSTIME,&t,NULL) && !close(fd) &&
                poll(&p,1,500)==1 && read(alias,&ticks,8)==8 && ticks==1 && !close(alias);'''
