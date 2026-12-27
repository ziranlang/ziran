"""Image-local descriptor semantics against static Android libc."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <sys/uio.h>'
    yield '''#ifdef __ANDROID__
extern int __open_2(const char *,int);
extern int __openat_2(int,const char *,int);
extern ssize_t __read_chk(int,void *,size_t,size_t);
extern ssize_t __write_chk(int,const void *,size_t,size_t);
extern ssize_t __pread_chk(int,void *,size_t,off_t,size_t);
extern ssize_t __pread64_chk(int,void *,size_t,off64_t,size_t);
extern ssize_t __pwrite_chk(int,const void *,size_t,off_t,size_t);
extern ssize_t __pwrite64_chk(int,const void *,size_t,off64_t,size_t);
#endif'''


def checks():
    for suffix in ('', '64'):
        for base in ('open', 'openat'):
            op = base + suffix
            at = 'AT_FDCWD,' if base == 'openat' else ''
            yield op, 'exclusive create and reopen', f'''
                int fd={op}({at}"out",O_CREAT|O_EXCL|O_WRONLY,0600); if (fd<0) return 61;
                ok = write(fd,"AB",2)==2 && !close(fd) && {op}({at}"out",O_CREAT|O_EXCL|O_RDWR,0600)==-1 &&
                     errno==EEXIST;
                fd={op}({at}"out",O_RDONLY); char b[3]={{0}};
                ok = ok && fd>=0 && read(fd,b,3)==2 && !strcmp(b,"AB");
                if (fd<0 || close(fd) || unlink("out")) return 62;'''
            yield op, 'missing file, no creation', f'errno=0; ok={op}({at}"missing",O_RDONLY)==-1 && errno==ENOENT;'
            yield op, 'truncate and append after seek', f'''
                if (!put_file("out")) return 63;
                int fd={op}({at}"out",O_RDWR|O_TRUNC|O_APPEND); if (fd<0) return 64;
                char b[4]={{0}};
                ok = !read(fd,b,1) && write(fd,"A",1)==1 && !lseek(fd,0,SEEK_SET) &&
                     write(fd,"B",1)==1 && pread(fd,b,4,0)==2 && !strcmp(b,"AB");
                if (close(fd) || unlink("out")) return 65;'''
        yield 'creat' + suffix, 'create then truncate', f'''
            int fd=creat{suffix}("out",0600); if (fd<0) return 66;
            if (write(fd,"A",1)!=1 || close(fd)) return 67;
            fd=creat{suffix}("out",0600); struct stat s;
            ok=fd>=0 && !stat("out",&s) && s.st_size==0 && read(fd,&s,1)==-1 && errno==EBADF;
            if (fd<0 || close(fd) || unlink("out")) return 68;'''
    for op in ('openat', 'openat64', '__openat_2'):
        yield op, 'retained directory after rename', f'''
            if (mkdir("before",0700) || !put_file("before/data")) return 69;
            int dir=open("before",O_RDONLY|O_DIRECTORY); if (dir<0 || rename("before","after")) return 70;
            int fd={op}(dir,"data",O_RDONLY); char b[5];
            ok=fd>=0 && read(fd,b,5)==5 && !memcmp(b,"abcde",5) && {op}(fd,"data",O_RDONLY)==-1 && errno==ENOTDIR;
            if (close(fd) || close(dir) || unlink("after/data") || rmdir("after")) return 71;'''
        yield op, 'reject invalid directory fd', f'errno=0; ok={op}(-2,"file",O_RDONLY)==-1 && errno==EBADF;'
    for op in ('__open_2', 'open', 'open64'):
        yield op, 'refuse final symlink', f'''
            if (!put_file("data") || symlink("data","alias")) return 72;
            int fd={op}("alias",O_RDONLY); char b[5];
            ok=fd>=0 && read(fd,b,5)==5 && !memcmp(b,"abcde",5) &&
               {op}("alias",O_RDONLY|O_NOFOLLOW)==-1 && errno==ELOOP;
            if (close(fd) || unlink("alias") || unlink("data")) return 73;'''
    start = '''if (!put_file("out")) return 74;
        int fd=open("out",O_RDWR); if (fd<0) return 75;
        char b[10]; memset(b,90,sizeof b);'''
    finish = '''if (close(fd) || unlink("out")) return 76;'''
    for op in ('read', 'write', 'pread', 'pwrite', 'pread64', 'pwrite64'):
        writing = 'write' in op
        for checked in (False, True):
            name = '__' + op + '_chk' if checked else op
            for size in (0, 2, 6):
                args = [str(size)] + (['2'] if op.startswith('p') else []) + (['sizeof b'] if checked else [])
                n = size if writing else min(3, size)
                expected = ('ab' + 'Z' * n + 'cde'[n:]) if writing else ('cde'[:n] + 'Z' * (9-n))
                prep = 'if (lseek(fd,2,SEEK_SET)!=2) return 77;'
                verify = (f'pread(fd,b,sizeof b,0)=={len(expected)} && ' if writing else '') + f'!memcmp(b,"{expected}",{len(expected)})'
                yield name, f'from byte two, length {size}', start + prep + f'''
                    ok={name}(fd,b,{','.join(args)})=={n} && lseek(fd,0,SEEK_CUR)=={2 if op.startswith('p') else 2+n} &&
                       {verify};''' + finish
            args = '1' + (',0' if op.startswith('p') else '') + (',1' if checked else '')
            yield name, 'invalid descriptor', f'char b=65;errno=0;ok={name}(-1,&b,{args})==-1 && errno==EBADF;'
    for op in ('lseek', 'lseek64'):
        for origin, offset, pos in [('SEEK_SET', 1, 1), ('SEEK_CUR', -1, 1), ('SEEK_END', 2, 7), ('SEEK_SET', -1, -1), ('99', 0, -1)]:
            check = 'errno==EINVAL && lseek(fd,0,SEEK_CUR)==2' if pos < 0 else f'lseek(fd,0,SEEK_CUR)=={pos}'
            yield op, f'{origin} offset {offset}', start + f'''
                if (lseek(fd,2,SEEK_SET)!=2) return 78;
                errno=0; ok={op}(fd,{offset},{origin})=={pos} && {check};''' + finish
        yield op, 'zero fill a hole', start + f'''
            ok={op}(fd,2,SEEK_END)==7 && write(fd,"x",1)==1 && pread(fd,b,8,0)==8 &&
               !memcmp(b,"abcde",5) && b[5]==0 && b[6]==0 && b[7]==120;''' + finish
    for op, call in [('dup', 'dup(fd)'), ('dup2', 'dup2(fd,41)'), ('dup3', 'dup3(fd,41,O_CLOEXEC)')]:
        yield op, 'shared offset and independent lifetime', start + f'''
            int other={call}; if (other<0) return 79;
            ok=other!=fd && (fcntl(other,F_GETFD)&FD_CLOEXEC)=={int(op=='dup3')} && read(other,b,2)==2 &&
               read(fd,b+2,1)==1 && !memcmp(b,"abc",3) && !close(other) && read(fd,b,1)==1 && b[0]==100;''' + finish
    yield 'dup2', 'old and new descriptor identical', start + 'ok=dup2(fd,fd)==fd && read(fd,b,1)==1;' + finish
    yield 'dup3', 'old and new descriptor identical', start + 'ok=dup3(fd,fd,0)==-1 && errno==EINVAL;' + finish
    yield 'close', 'double close and stale fd', start + '''
        ok=!close(fd) && close(fd)==-1 && errno==EBADF && read(fd,b,1)==-1 && errno==EBADF;
        if (unlink("out")) return 80;'''
    yield 'fcntl', 'descriptor flags independent and status flags shared', start + '''
        int other=fcntl(fd,F_DUPFD_CLOEXEC,42); if (other<42) return 81;
        ok=fcntl(fd,F_GETFD)==0 && fcntl(other,F_GETFD)==FD_CLOEXEC && !fcntl(other,F_SETFD,0) &&
           fcntl(other,F_GETFD)==0 && !fcntl(other,F_SETFL,O_APPEND) && (fcntl(fd,F_GETFL)&O_APPEND) &&
           write(fd,"x",1)==1 && lseek(other,0,SEEK_CUR)==6;
        if (close(other)) return 82;''' + finish
    for suffix in ('', '64'):
        op = 'fstat' + suffix
        yield op, 'unlinked file held open', start + f'''
            struct stat{suffix} info;
            ok=!unlink("out") && !{op}(fd,&info) && info.st_nlink==0 && info.st_size==5 && S_ISREG(info.st_mode) &&
               read(fd,b,5)==5 && !memcmp(b,"abcde",5);
            if (close(fd)) return 83;'''
        for length in (-1, 0, 2, 9):
            expect = 'r==-1 && errno==EINVAL' if length < 0 else 'r==0'
            yield 'ftruncate' + suffix, f'resize to {length}, preserve offset', start + f'''
                if (lseek(fd,4,SEEK_SET)!=4) return 84;
                errno=0; int r=ftruncate{suffix}(fd,{length});
                ok={expect} && lseek(fd,0,SEEK_CUR)==4 && lseek(fd,0,SEEK_END)=={5 if length<0 else length};''' + finish
    yield 'fchmod', 'shared inode permissions', start + '''
        struct stat info; ok=!fchmod(fd,0640) && !stat("out",&info) && (info.st_mode&0777)==0640;''' + finish
    yield 'fchdir', 'change by open directory', '''
        if (mkdir("base",0700)) return 85;
        int fd=open("base",O_RDONLY|O_DIRECTORY); if (fd<0) return 86;
        char path[4096]; ok=!fchdir(fd) && getcwd(path,sizeof path) && ends_in(path,"/base");
        if (close(fd) || chdir("..") || rmdir("base")) return 87;'''
    for name in ('readv', 'writev', 'preadv', 'pwritev', 'preadv64', 'pwritev64'):
        for count in (0, 2, 3):
            offset = ',1' if name.startswith('p') else ''
            n = {0: 0, 2: 2, 3: 5 if 'write' in name else 4}[count]
            expected = ('a' + 'Z' * n + 'bcde'[n:]) if 'write' in name else 'bcde'[:n] + 'Z' * (6-n)
            validate = (f'pread(fd,b,10,0)=={len(expected)} && ' if 'write' in name else '') + f'!memcmp(b,"{expected}",{len(expected)})'
            yield name, f'{count} buffers including empty', start + f'''
                struct iovec v[3]={{{{b,2}},{{b+2,0}},{{b+2,3}}}};
                if (lseek(fd,1,SEEK_SET)!=1) return 88;
                ok={name}(fd,v,{count}{offset})=={n} && lseek(fd,0,SEEK_CUR)=={1 if offset else 1+n} &&
                   {validate};''' + finish
