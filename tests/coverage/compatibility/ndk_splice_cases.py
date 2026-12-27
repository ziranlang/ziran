"""Pipe transfers, vector boundaries, offset sharing and failures."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <signal.h>'
    yield '#include <unistd.h>'
    yield '#include <sys/uio.h>'


def checks():
    start = '''int a[2], b[2]; if(pipe2(a,O_NONBLOCK) || pipe2(b,O_NONBLOCK)) return 10;
        char out[16]={0}; errno=0;'''
    finish = '''if(close(a[0]) || close(a[1]) || close(b[0]) || close(b[1])) return 11;'''
    for name in ('splice', 'tee'):
        def call(src='a[0]', dst='b[1]', size=4, flags='SPLICE_F_NONBLOCK'):
            args = f'{src},NULL,{dst},NULL' if name=='splice' else f'{src},{dst}'
            return f'{name}({args},{size},{flags})'
        for size in (1, 3, 8):
            n = min(size, 5)
            keep = 'abcde'[n:] if name=='splice' else 'abcde'
            check = f'read(a[0],out,8)=={len(keep)} && !memcmp(out,"{keep}",{len(keep)})' if keep else 'read(a[0],out,8)==-1 && errno==EAGAIN'
            yield name, f'transfer {size} of five bytes', start + f'''
                ok=write(a[1],"abcde",5)==5 && {call(size=size)}=={n} && read(b[0],out,8)=={n} &&
                    !memcmp(out,"abcde",{n}) && {check};''' + finish
        yield name, 'empty nonblocking pipe', start + f'ok={call()}==-1 && errno==EAGAIN;' + finish
        yield name, 'zero length does not consume bytes', start + f'''
            ok=write(a[1],"x",1)==1 && !{call(size=0)} && read(a[0],out,1)==1 && out[0]=='x';''' + finish
        yield name, 'empty pipe with no writer', start + f'''
            ok=!close(a[1]) && !{call()} && !close(a[0]) && !close(b[0]) && !close(b[1]);'''
        for label, expr, error in [('same pipe', call(dst='a[1]'), 'EINVAL'),
                                   ('bad input', call(src='-1'), 'EBADF'),
                                   ('bad output', call(dst='-1'), 'EBADF'),
                                   ('wrong direction', call(src='a[1]'), 'EBADF'),
                                   ('invalid flags', call(flags='256'), 'EINVAL')]:
            yield name, label, start + f'''if(write(a[1],"a",1)!=1) return 12;
                ok={expr}==-1 && errno=={error} && read(a[0],out,1)==1 && out[0]=='a';''' + finish
    fd = '''int fd=open("transfer",O_RDWR|O_CREAT|O_EXCL,0600); if(fd<0 || unlink("transfer") ||
        write(fd,"abcdef",6)!=6 || lseek(fd,2,SEEK_SET)!=2)return 13; off64_t pos=1;'''
    for ptr, data, final, cursor in [('NULL','cde',1,5),('&pos','bcd',4,2)]:
        yield 'splice', 'file into pipe at '+ptr, start + fd + f'''
            ok=splice(fd,{ptr},b[1],NULL,3,SPLICE_F_MOVE|SPLICE_F_MORE)==3 && pos=={final} &&
                lseek(fd,0,SEEK_CUR)=={cursor} && read(b[0],out,8)==3 && !strcmp(out,"{data}") && !close(fd);''' + finish
        data='abXYZf' if ptr=='NULL' else 'aXYZef'
        yield 'splice', 'pipe into file at '+ptr, start + fd + f'''
            ok=write(a[1],"XYZ",3)==3 && splice(a[0],NULL,fd,{ptr},6,0)==3 && pos=={final} &&
                lseek(fd,0,SEEK_CUR)=={cursor} && pread(fd,out,8,0)==6 && !strcmp(out,"{data}") && !close(fd);''' + finish
    for label, args, error in [('input pipe offset','a[0],&pos,fd,NULL','ESPIPE'),
                               ('output pipe offset','fd,NULL,b[1],&pos','ESPIPE'),
                               ('two files','fd,NULL,fd,NULL','EINVAL')]:
        yield 'splice', label, start + fd + f'''
            ok=write(a[1],"xyz",3)==3 && splice({args},3,SPLICE_F_NONBLOCK)==-1 && errno=={error} && pos==1 &&
                lseek(fd,0,SEEK_CUR)==2 && read(a[0],out,3)==3 && !strcmp(out,"xyz") && !close(fd);''' + finish
    vectors = '''char x[3]="xy",y[4]="abc";struct iovec v[3]={{x,2},{NULL,0},{y,3}};'''
    yield 'vmsplice', 'gather with empty middle vector', start + vectors + '''
        ok=vmsplice(a[1],v,3,0)==5 && read(a[0],out,8)==5 && !strcmp(out,"xyabc");''' + finish
    yield 'vmsplice', 'scatter with short final read', start + vectors + '''
        ok=write(a[1],"1234",4)==4 && vmsplice(a[0],v,3,SPLICE_F_NONBLOCK)==4 &&
            !strcmp(x,"12") && !strcmp(y,"34c");''' + finish
    yield 'vmsplice', 'zero vectors', start + vectors + 'ok=!vmsplice(a[1],v,0,0);' + finish
    for label, expr, error in [('empty pipe','a[0],v,3,SPLICE_F_NONBLOCK','EAGAIN'),
                               ('invalid descriptor','-1,v,3,0','EBADF'),
                               ('invalid flags','a[1],v,3,256','EINVAL'),
                               ('too many vectors','a[1],v,1025,0','EINVAL')]:
        yield 'vmsplice', label, start + vectors + f'ok=vmsplice({expr})==-1 && errno=={error};' + finish
    yield 'splice', 'append destination leaves source intact', start + fd + '''
        ok=!fcntl(fd,F_SETFL,O_APPEND) && write(a[1],"abc",3)==3 &&
           splice(a[0],NULL,fd,NULL,2,SPLICE_F_NONBLOCK)==-1 && errno==EINVAL &&
           read(a[0],out,8)==3 && !strcmp(out,"abc") && !close(fd);''' + finish
    yield 'splice', 'negative file offset leaves pipe untouched', start + fd + '''
        pos=-1;ok=splice(fd,&pos,b[1],NULL,3,0)==-1 && errno==EINVAL && pos==-1 &&
           read(b[0],out,1)==-1 && errno==EAGAIN && !close(fd);''' + finish
    yield 'tee', 'regular file is not a pipe', start + fd + '''
        ok=tee(fd,b[1],3,SPLICE_F_NONBLOCK)==-1 && errno==EINVAL && lseek(fd,0,SEEK_CUR)==2 && !close(fd);''' + finish
    yield 'vmsplice', 'regular file is not a pipe', start + fd + vectors + '''
        ok=vmsplice(fd,v,3,SPLICE_F_NONBLOCK)==-1 && errno==EBADF && lseek(fd,0,SEEK_CUR)==2 && !close(fd);''' + finish
    for name, expr in [('splice','splice(a[0],NULL,b[1],NULL,1,SPLICE_F_NONBLOCK)'),
                       ('tee','tee(a[0],b[1],1,SPLICE_F_NONBLOCK)'),
                       ('vmsplice','vmsplice(a[0],v,1,SPLICE_F_NONBLOCK)')]:
        yield name, 'per-call nonblocking does not change status flags', start + vectors + f'''
            ok=!fcntl(a[0],F_SETFL,0) && {expr}==-1 && errno==EAGAIN && !(fcntl(a[0],F_GETFL)&O_NONBLOCK);''' + finish
    for name, expr in [('splice','splice(a[0],NULL,b[1],NULL,2,0)'),
                       ('tee','tee(a[0],b[1],2,0)'),
                       ('vmsplice','vmsplice(b[1],v,1,0)')]:
        yield name, 'broken output with SIGPIPE ignored leaves input intact', start + vectors + f'''
            if(write(a[1],"ok",2)!=2 || close(b[0]) || signal(SIGPIPE,SIG_IGN)==SIG_ERR) return 14;
            ok={expr}==-1 && errno==EPIPE && read(a[0],out,2)==2 && !strcmp(out,"ok");
            if(signal(SIGPIPE,SIG_DFL)==SIG_ERR || close(a[0]) || close(a[1]) || close(b[1])) return 15;'''
    yield 'vmsplice', 'writer closed after short vector read', start + vectors + '''
        ok=write(a[1],"z",1)==1 && !close(a[1]) && vmsplice(a[0],v,3,0)==1 && !strcmp(x,"zy") &&
            !vmsplice(a[0],v,3,0) && !close(a[0]) && !close(b[0]) && !close(b[1]);'''
    yield 'splice', 'file at EOF preserves offset and empty output', start + fd + '''
        pos=6;ok=!splice(fd,&pos,b[1],NULL,5,0) && pos==6 && lseek(fd,0,SEEK_CUR)==2 &&
            read(b[0],out,1)==-1 && errno==EAGAIN && !close(fd);''' + finish
    yield 'splice', 'negative output offset leaves input intact', start + fd + '''
        pos=-1;ok=write(a[1],"q",1)==1 && splice(a[0],NULL,fd,&pos,2,0)==-1 && errno==EINVAL &&
            read(a[0],out,1)==1 && *out=='q' && pos==-1 && lseek(fd,0,SEEK_CUR)==2 && !close(fd);''' + finish
    yield 'splice', 'overlapping output sees prior writes to the same file', start + fd + '''
        off64_t to=15;pos=6;
        ok=pwrite(fd,"abcdefghijklmnopqr",18,0)==18 && splice(fd,&pos,a[1],NULL,12,0)==12 &&
            splice(a[0],NULL,fd,&to,12,0)==12 && pos==18 && to==27 && lseek(fd,0,SEEK_CUR)==2 &&
            pread(fd,out,12,15)==12 && !memcmp(out,"ghijklmnoghi",12) && !close(fd);''' + finish
    yield 'tee', 'file changes visible through both pipes after close', start + fd + '''
        ok=splice(fd,&pos,a[1],NULL,5,0)==5 && tee(a[0],b[1],5,0)==5 &&
            pwrite(fd,"XY",2,2)==2 && !close(fd) && read(a[0],out,5)==5 &&
            read(b[0],out+5,2)==2 && read(b[0],out+7,3)==3 && !memcmp(out,"bXYefbXYef",10);''' + finish
    for length, expected in [(0, 'abcdef!'), (3, r'abc\0\0\0!')]:
        yield 'splice', f'queued bytes after truncate to {length}', start + fd + f'''
            pos=0;ok=splice(fd,&pos,a[1],NULL,6,0)==6 && write(a[1],"!",1)==1 &&
                !ftruncate(fd,{length}) && !close(fd) && read(a[0],out,7)==7 &&
                !memcmp(out,"{expected}",7);''' + finish
    yield 'splice', 'reopening for write detaches queued pages before regrowth', start + '''
        int fd=open("reopen",O_RDWR|O_CREAT|O_EXCL,0600); off64_t pos=0;
        if(fd<0 || write(fd,"old",3)!=3 || splice(fd,&pos,a[1],NULL,3,0)!=3) return 16;
        FILE *f=fopen("reopen","w");
        ok=f && fwrite("new",1,3,f)==3 && !fclose(f) && !unlink("reopen") &&
            pread(fd,out,3,0)==3 && !close(fd) && read(a[0],out+3,3)==3 &&
            !memcmp(out,"newold",6);''' + finish
