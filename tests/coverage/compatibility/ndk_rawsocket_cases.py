"""LP32 direct socket creation and connections within a private AF_UNIX namespace."""


def declarations():
    for header in ('sys/socket.h', 'sys/un.h', 'unistd.h', 'fcntl.h'):
        yield f'#include <{header}>'
    yield '''#ifdef __ANDROID__
    int __socket(int, int, int);
    int __connect(int, const struct sockaddr *, socklen_t);
    #endif'''


def checks():
    kinds = ('SOCK_STREAM', 'SOCK_SEQPACKET', 'SOCK_DGRAM')
    for kind in kinds:
        for flags in ('0', 'SOCK_CLOEXEC', 'SOCK_NONBLOCK', 'SOCK_CLOEXEC|SOCK_NONBLOCK'):
            yield '__socket', f'{kind} flags {flags}', f'''
                int fd=__socket(AF_UNIX,{kind}|{flags},0);
                int type=-1, status=fcntl(fd,F_GETFL); socklen_t n=sizeof type;
                ok=fd>=0 && status>=0 && !getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&n) && type=={kind} && n==sizeof type &&
                   fcntl(fd,F_GETFD)=={'FD_CLOEXEC' if 'CLOEXEC' in flags else '0'} &&
                   (status&O_NONBLOCK)=={'O_NONBLOCK' if 'NONBLOCK' in flags else '0'} && !close(fd);'''
    for args, error in [('AF_UNIX,SOCK_STREAM|0x10000000,0', 'EINVAL'), ('AF_UNIX,SOCK_STREAM,222', 'EPROTONOSUPPORT'),
                        ('AF_UNIX,11,0', 'EINVAL'), ('AF_UNIX,15,0', 'EINVAL'),
                        ('AF_UNIX,11|SOCK_NONBLOCK|SOCK_CLOEXEC,0', 'EINVAL'),
                        ('AF_UNIX,0,0', 'ESOCKTNOSUPPORT'), ('-1,SOCK_STREAM,0', 'EAFNOSUPPORT')]:
        yield '__socket', args, f'errno=0; ok=__socket({args})==-1 && errno=={error};'
    yield '__connect', 'bad descriptor', 'ok=__connect(-1,NULL,0)==-1 && errno==EBADF;'
    yield '__connect', 'pipe descriptor', '''
        int f[2]; if (pipe(f)) return 80;
        ok=__connect(f[0],NULL,0)==-1 && errno==ENOTSOCK && !close(f[0]) && !close(f[1]);'''
    end = ' if (close(client) || close(server)) return 81;'
    for kind in kinds:
        setup = f'''
            int server=socket(AF_UNIX,{kind}|SOCK_NONBLOCK,0), client=__socket(AF_UNIX,{kind}|SOCK_NONBLOCK,0);
            struct sockaddr_un a={{0}}; a.sun_family=AF_UNIX;
            struct sockaddr *addr=(struct sockaddr *)&a; socklen_t n=sizeof a;
            if (client<0 || server<0 || bind(server,addr,sizeof(sa_family_t)) || getsockname(server,addr,&n)) return 82;
            char data[8];'''
        yield '__connect', f'{kind} short address', setup + '''
            ok=__connect(client,addr,1)==-1 && errno==EINVAL;''' + end
        yield '__connect', f'{kind} missing address', setup + '''
            ok=__connect(client,NULL,n)==-1 && errno==EFAULT;''' + end
        if kind != 'SOCK_DGRAM':
            yield '__connect', f'{kind} bound without listen', setup + '''
                ok=__connect(client,addr,n)==-1 && errno==ECONNREFUSED;''' + end
            setup += '''
                if (listen(server,1) || __connect(client,addr,n)) return 83;'''
            yield '__connect', f'{kind} already connected', setup + '''
                ok=__connect(client,addr,n)==-1 && errno==EISCONN;''' + end
            yield '__connect', f'{kind} duplex data', setup + '''
                int peer=accept(server,NULL,NULL);
                ok=peer>=0 && write(client,"abc",3)==3 && read(peer,data,3)==3 && write(peer,"xy",2)==2 &&
                   read(client,data+3,2)==2 && !memcmp(data,"abcxy",5) && !close(peer);''' + end
        else:
            yield '__connect', 'datagram destination and disconnect', setup + '''
                struct sockaddr unspec={0}; struct sockaddr_un out; socklen_t m=sizeof out;
                ok=!__connect(client,addr,n) && !getpeername(client,(struct sockaddr *)&out,&m) && m==n &&
                   !memcmp(&a,&out,n) && write(client,"pkt",3)==3 && read(server,data,8)==3 && !memcmp(data,"pkt",3) &&
                   !__connect(client,&unspec,sizeof(sa_family_t)) &&
                   getpeername(client,(struct sockaddr *)&out,&m)==-1 && errno==ENOTCONN;''' + end
