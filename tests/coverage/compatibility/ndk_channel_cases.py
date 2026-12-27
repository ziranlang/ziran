"""Anonymous pipe endpoints and event counters shared by duplicated descriptors."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '#include <stdint.h>'
    yield '#include <signal.h>'
    yield '#include <sys/eventfd.h>'
    yield '#include <sys/uio.h>'
    yield '''static volatile sig_atomic_t pipe_signal;
        static void broken_pipe(int number) { pipe_signal = number; }'''


def checks():
    for name, call in [('pipe', 'pipe(p)'), ('pipe2', 'pipe2(p,O_CLOEXEC|O_NONBLOCK)')]:
        start = f'int p[2]; if ({call}) return 10;'
        flags = 'O_NONBLOCK' if name == 'pipe2' else '0'
        cloexec = 'FD_CLOEXEC' if name == 'pipe2' else '0'
        yield name, 'endpoint modes and descriptor flags', start + f'''
            ok=p[0]!=p[1] && (fcntl(p[0],F_GETFL)&(O_ACCMODE|O_NONBLOCK))==({flags}|O_RDONLY) &&
               (fcntl(p[1],F_GETFL)&(O_ACCMODE|O_NONBLOCK))==({flags}|O_WRONLY) &&
               fcntl(p[0],F_GETFD)=={cloexec} && fcntl(p[1],F_GETFD)=={cloexec};
            if (close(p[0]) || close(p[1])) return 11;'''
        yield name, 'partial read, append, duplicate writer and final EOF', start + r'''
            int writer=dup(p[1]); char b[8]={0};
            if (writer<0 || write(p[1],"a\0bc",4)!=4 || close(p[1])) return 12;
            ok=read(p[0],b,2)==2 && write(writer,"de",2)==2 && !close(writer) &&
               read(p[0],b+2,6)==4 && !memcmp(b,"a\0bcde",6) && !read(p[0],b,1);
            if (close(p[0])) return 13;'''
        yield name, 'nonseekable and unidirectional', start + '''
            char b=0;
            ok=lseek(p[0],0,SEEK_SET)==-1 && errno==ESPIPE && pread(p[0],&b,1,0)==-1 && errno==ESPIPE &&
               pwrite(p[1],&b,1,0)==-1 && errno==ESPIPE && write(p[0],&b,1)==-1 && errno==EBADF &&
               read(p[1],&b,1)==-1 && errno==EBADF;
            if (close(p[0]) || close(p[1])) return 14;'''
        yield name, 'nonblocking empty versus EOF through a duplicated reader', start + '''
            int reader=dup(p[0]); char b=1;
            if (reader<0 || fcntl(reader,F_SETFL,O_NONBLOCK)) return 15;
            ok=(fcntl(p[0],F_GETFL)&O_NONBLOCK) && !read(p[0],&b,0) && read(reader,&b,1)==-1 &&
               errno==EAGAIN && !close(p[1]) && !read(reader,&b,1) && b==1;
            if (close(p[0]) || close(reader)) return 16;'''
        yield name, 'SIGPIPE only after the final reader closes', start + '''
            int reader=dup(p[0]); pipe_signal=0;
            void (*old)(int)=signal(SIGPIPE,broken_pipe);
            if (reader<0 || old==SIG_ERR || close(p[0])) return 17;
            ok=write(p[1],"x",1)==1 && !pipe_signal && !close(reader) &&
               write(p[1],"y",1)==-1 && errno==EPIPE && pipe_signal==SIGPIPE;
            if (signal(SIGPIPE,old)==SIG_ERR || close(p[1])) return 18;'''
        yield name, 'vector boundaries and closed writer', start + '''
            char a[4]="abc", b[3]="de", buf[8]={0};
            struct iovec out[2]={{a,3},{b,2}}, in[2]={{buf,2},{buf+2,5}};
            ok=writev(p[1],out,2)==5 && !close(p[1]) && readv(p[0],in,2)==5 && !strcmp(buf,"abcde");
            if (close(p[0])) return 19;'''
    yield 'pipe2', 'invalid flag leaves output untouched', '''
        int p[2]={-8,-9}; ok=pipe2(p,O_APPEND)==-1 && errno==EINVAL && p[0]==-8 && p[1]==-9;'''
    yield 'pipe2', 'atomic writes under back pressure, drain and reuse', '''
        int p[2]; if (pipe2(p,O_NONBLOCK)) return 20;
        char page[4096], copy[4096]; memset(page,0xa5,sizeof page);
        int count=0; while(count<512 && write(p[1],page,sizeof page)==sizeof page) count++;
        ok=count>0 && count<512 && errno==EAGAIN && write(p[1],page,1)==-1 && errno==EAGAIN;
        if (!ok || read(p[0],copy,sizeof copy)!=sizeof copy) return 21;
        ok=!memcmp(page,copy,sizeof page) && write(p[1],"a",1)==1;
        if (close(p[0]) || close(p[1])) return 22;'''
    for flags in ('0', 'EFD_SEMAPHORE', 'EFD_NONBLOCK', 'EFD_NONBLOCK|EFD_CLOEXEC|EFD_SEMAPHORE'):
        yield 'eventfd', flags + ' initial counter and flags', f'''
            int fd=eventfd(3,{flags}); if(fd<0) return 23;
            eventfd_t n=0;
            ok=fcntl(fd,F_GETFD)==((({flags})&EFD_CLOEXEC)?FD_CLOEXEC:0) &&
               (fcntl(fd,F_GETFL)&(O_NONBLOCK|O_ACCMODE))==(O_RDWR|(({flags})&EFD_NONBLOCK)) &&
               read(fd,&n,sizeof n)==sizeof n && n==((({flags})&EFD_SEMAPHORE)?1:3);
            if(close(fd)) return 24;'''
    yield 'eventfd', 'unknown flag', 'ok=eventfd(0,0x200)==-1 && errno==EINVAL;'
    for name in ('eventfd_read', 'eventfd_write'):
        call = 'eventfd_read(-1,&v)' if name == 'eventfd_read' else 'eventfd_write(-1,v)'
        yield name, 'bad descriptor', f'eventfd_t v=42; ok={call}==-1 && errno==EBADF && v==42;'
        yield name, 'shared 64-bit sum, read drains counter', '''
            int fd=eventfd(3,EFD_NONBLOCK), other=dup(fd); eventfd_t v=0;
            if (fd<0 || other<0) return 25;
            ok=!eventfd_write(fd,0x100000005ULL) && !eventfd_write(other,7) && !close(fd) &&
               !eventfd_read(other,&v) && v==0x10000000fULL && eventfd_read(other,&v)==-1 &&
               errno==EAGAIN && v==0x10000000fULL;
            if (close(other)) return 26;'''
        yield name, 'semaphore decrements, zero write and exhaustion', '''
            int fd=eventfd(0,EFD_SEMAPHORE|EFD_NONBLOCK); eventfd_t v=0;
            if(fd<0) return 27;
            ok=!eventfd_write(fd,2) && !eventfd_read(fd,&v) && v==1 && !eventfd_read(fd,&v) &&
               v==1 && !eventfd_write(fd,0) && eventfd_read(fd,&v)==-1 && errno==EAGAIN;
            if(close(fd)) return 28;'''
        yield name, 'maximum counter, overflow and forbidden value', '''
            int fd=eventfd(0,EFD_NONBLOCK); eventfd_t v=0; if(fd<0) return 29;
            ok=eventfd_write(fd,UINT64_MAX)==-1 && errno==EINVAL && !eventfd_write(fd,UINT64_MAX-1) &&
               eventfd_write(fd,1)==-1 && errno==EAGAIN && !eventfd_read(fd,&v) && v==UINT64_MAX-1;
            if(close(fd)) return 30;'''
    yield 'eventfd', 'short buffers preserve counter, oversized read writes eight bytes', '''
        int fd=eventfd(41,EFD_NONBLOCK); eventfd_t v[2]={17,29}; if(fd<0) return 31;
        ok=read(fd,v,7)==-1 && errno==EINVAL && write(fd,v,7)==-1 && errno==EINVAL &&
           read(fd,v,sizeof v)==8 && v[0]==41 && v[1]==29;
        if(close(fd)) return 32;'''
