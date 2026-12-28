"""Compare raw descriptor controls with their public callers and actual pipe I/O."""


def declarations():
    for header in ('sys/ioctl.h', 'fcntl.h', 'unistd.h', 'sys/socket.h'):
        yield f'#include <{header}>'
    yield '''#ifdef __ANDROID__
    int __fcntl64(int, int, unsigned long);
    int __ioctl(int, unsigned long, void *);
    #endif'''


def checks():
    pipe = 'int p[2]; if (pipe(p)) return 70; errno=57;'
    done = ' if (close(p[0]) || close(p[1])) return 71;'
    for op in ('F_GETFL', 'F_SETFL', 'F_GETFD', 'F_SETFD', 'F_DUPFD', 'F_DUPFD_CLOEXEC'):
        yield '__fcntl64', f'{op} invalid descriptor', f'errno=0; ok=__fcntl64(-1,{op},0)==-1 && errno==EBADF;'
    for end in (0, 1):
        yield '__fcntl64', f'pipe end {end} access mode', pipe + f'''
            int flags=__fcntl64(p[{end}],F_GETFL,0);
            ok=flags>=0 && errno==57 && (flags&O_ACCMODE)=={'O_WRONLY' if end else 'O_RDONLY'} &&
               flags==fcntl(p[{end}],F_GETFL);''' + done
    for op in ('F_DUPFD', 'F_DUPFD_CLOEXEC'):
        closeflag = 'FD_CLOEXEC' if op == 'F_DUPFD_CLOEXEC' else '0'
        yield '__fcntl64', f'{op} negative minimum', pipe + f'''
            ok=__fcntl64(p[0],{op},-1)==-1 && errno==EINVAL;''' + done
        for low in (0, 32, 63):
            yield '__fcntl64', f'{op} minimum {low} shares queue', pipe + f'''
                int other=__fcntl64(p[0],{op},{low}); char b[3];
                ok=other>={low} && other!=p[0] && errno==57 && fcntl(other,F_GETFD)=={closeflag} &&
                   write(p[1],"xyz",3)==3 && read(other,b,2)==2 && read(p[0],b+2,1)==1 &&
                   !memcmp(b,"xyz",3) && !close(other);''' + done
    for flags in ('0', 'FD_CLOEXEC', '0x100', '0x101'):
        yield '__fcntl64', f'descriptor flags {flags}', pipe + f'''
            int other=dup(p[0]); if (other<0) return 72;
            ok=!__fcntl64(other,F_SETFD,{flags}) && errno==57 && __fcntl64(other,F_GETFD,0)==({flags}&FD_CLOEXEC) &&
               !fcntl(p[0],F_GETFD) && !close(other);''' + done
    for flags in ('0', 'O_APPEND', 'O_NONBLOCK', 'O_APPEND|O_NONBLOCK'):
        yield '__fcntl64', f'shared file flags {flags}', pipe + f'''
            int other=dup(p[0]); if (other<0) return 73;
            ok=!__fcntl64(other,F_SETFL,{flags}) && errno==57 &&
               (fcntl(p[0],F_GETFL)&(O_APPEND|O_NONBLOCK))==({flags}) &&
               __fcntl64(other,F_GETFL,0)==fcntl(p[0],F_GETFL) && !close(other);''' + done
    for op in ('FIONREAD', 'FIONBIO', 'FIOCLEX', 'FIONCLEX', 'TIOCGWINSZ', '0x78ff'):
        yield '__ioctl', f'{op} bad descriptor', f'''
            int v=9; errno=0; ok=__ioctl(-1,{op},&v)==-1 && errno==EBADF && v==9;'''
    for op, error in [('FIONREAD','EFAULT'), ('FIONBIO','EFAULT'), ('TIOCGWINSZ','ENOTTY'),
                      ('TIOCSWINSZ','ENOTTY'), ('0x78ff','ENOTTY')]:
        yield '__ioctl', f'{op} null argument on pipe', pipe + f'''
            ok=__ioctl(p[0],{op},NULL)==-1 && errno=={error};''' + done
    yield '__ioctl', 'descriptor flags do not propagate to alias', pipe + '''
        int other=dup(p[0]); if (other<0) return 74;
        ok=!__ioctl(other,FIOCLEX,NULL) && errno==57 && fcntl(other,F_GETFD)==FD_CLOEXEC &&
           !fcntl(p[0],F_GETFD) && !__ioctl(other,FIONCLEX,NULL) && !fcntl(other,F_GETFD) && !close(other);''' + done
    for enabled in (1, 0, -2):
        yield '__ioctl', f'nonblocking value {enabled}', pipe + f'''
            int other=dup(p[0]), flag={enabled}; if (other<0 || fcntl(other,F_SETFL,flag?0:O_NONBLOCK)) return 75;
            ok=!__ioctl(other,FIONBIO,&flag) && flag=={enabled} && !!(fcntl(p[0],F_GETFL)&O_NONBLOCK)==!!flag &&
               !(fcntl(p[1],F_GETFL)&O_NONBLOCK) && !close(other);''' + done
    for count in (0, 2, 5):
        yield '__ioctl', f'pipe remaining after {count} bytes', pipe + f'''
            char b[5]; int out[3]={{123,-1,321}};
            if (write(p[1],"hello",5)!=5 || read(p[0],b,{count})!={count}) return 76;
            ok=!__ioctl(p[0],FIONREAD,out+1) && out[0]==123 && out[1]=={5-count} && out[2]==321 &&
               !__ioctl(p[1],FIONREAD,out+1) && out[1]=={5-count};''' + done
    for kind, count in [('SOCK_STREAM',5), ('SOCK_DGRAM',2), ('SOCK_SEQPACKET',5)]:
        yield '__ioctl', f'{kind} queued bytes', f'''
            int p[2], n=-1;
            if (socketpair(AF_UNIX,{kind},0,p) || write(p[1],"ab",2)!=2 || write(p[1],"cde",3)!=3) return 77;
            ok=!__ioctl(p[0],FIONREAD,&n) && n=={count};''' + done
