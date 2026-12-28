"""Private LP32 exports with return values distinct from the public C API."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '#include <sys/resource.h>'
    yield '#include <sys/vfs.h>'
    yield '#include <sys/stat.h>'
    yield '''#ifdef __ANDROID__
    pid_t __getpid(void);
    int __getcwd(char *, size_t);
    int __getpriority(int, id_t);
    int __openat(int, const char *, int, mode_t);
    int __llseek(int, unsigned long, unsigned long, off64_t *, int);
    int __statfs64(const char *, size_t, struct statfs64 *);
    int __fstatfs64(int, size_t, struct statfs64 *);
    #endif'''


def checks():
    yield '__getpid', 'live process identity and preserved errno', '''
        errno=57; pid_t p=__getpid();
        ok=errno==57 && p>0 && p==getpid() && p==__getpid();'''
    cwd = '''
        char expected[4096], buf[4097];
        if (!getcwd(expected,sizeof expected)) return 81;
        size_t n=strlen(expected)+1;
        memset(buf,87,sizeof buf); errno=57;'''
    for size in ('n', 'sizeof buf'):
        yield '__getcwd', 'length including terminator, ' + size, cwd + f'''
            int rc=__getcwd(buf,{size});
            ok=rc==(int)n && errno==57 && !memcmp(buf,expected,n) && buf[n]==87;'''
    for size in ('0', '1', 'n-1'):
        yield '__getcwd', 'short buffer, ' + size, cwd + f'''
            ok=__getcwd(buf,{size})==-1 && errno==ERANGE && buf[0]==87 && buf[n-1]==87;'''
    yield '__getcwd', 'no allocation for null buffer', cwd + '''
        ok=__getcwd(NULL,sizeof buf)==-1 && errno==EFAULT;'''
    yield '__getcwd', 'changed directory and restored parent', cwd + """
        if (mkdir("raw-cwd",0700) || chdir("raw-cwd")) return 91;
        int count=__getcwd(buf,sizeof buf);
        ok=count>8 && !strcmp(buf+count-8,"raw-cwd") && buf[count]==87;
        if (chdir("..") || rmdir("raw-cwd")) return 92;
        ok=ok && __getcwd(buf,n)==(int)n && !strcmp(expected,buf);"""
    for key, who in [('PRIO_PROCESS', '0'), ('PRIO_PROCESS', 'gettid()'),
                     ('PRIO_USER', '0'), ('PRIO_PGRP', '0')]:
        yield '__getpriority', key + ', ' + who, f'''
            errno=0; int nice_value=getpriority({key},{who});
            if (errno) return 82;
            errno=57; int raw=__getpriority({key},{who});
            ok=errno==57 && raw>=1 && raw<=40 && raw==20-nice_value;'''
    for key, who, error in [('-1', 0, 'EINVAL'), ('3', 0, 'EINVAL'), ('PRIO_PROCESS', 100000000, 'ESRCH')]:
        yield '__getpriority', f'{key}, {who}', f'''
            errno=57; ok=__getpriority({key},{who})==-1 && errno=={error};'''
    yield '__openat', 'create, write and check exclusive reopen', '''
        int fd=__openat(AT_FDCWD,"raw-file",O_CREAT|O_EXCL|O_RDWR|O_CLOEXEC,0600);
        if (fd<0) return 83;
        ok=fcntl(fd,F_GETFD)==FD_CLOEXEC && write(fd,"xyz",3)==3 &&
           __openat(AT_FDCWD,"raw-file",O_CREAT|O_EXCL|O_RDWR,0600)==-1 && errno==EEXIST;
        if (close(fd) || unlink("raw-file")) return 84;'''
    yield '__openat', 'relative directory descriptor', '''
        int dir=open(".",O_DIRECTORY|O_RDONLY);
        if (dir<0) return 85;
        int fd=__openat(dir,"raw-at",O_CREAT|O_RDWR|O_EXCL,0600);
        if (fd<0) return 86;
        ok=write(fd,"abc",3)==3 && !unlinkat(dir,"raw-at",0);
        if (close(fd) || close(dir)) return 87;'''
    for fd, error in [('AT_FDCWD', 'ENOENT'), ('-1', 'EBADF')]:
        yield '__openat', 'absent path via ' + fd, f'''
            errno=57; ok=__openat({fd},"raw-missing",O_RDONLY,0)==-1 && errno=={error};'''
    create = '''
        int fd=open("raw-seek",O_CREAT|O_EXCL|O_RDWR,0600);
        if (fd<0 || unlink("raw-seek") || write(fd,"abcd",4)!=4) return 88;
        off64_t pos=93; errno=57;'''
    close = ' if (close(fd)) return 89;'
    for high, low, origin, result in [('0', '2', 'SEEK_SET', '2'), ('1', '5', 'SEEK_SET', '4294967301LL'),
                                      ('0', '0xffffffffUL', 'SEEK_SET', '4294967295LL'),
                                      ('0xffffffffUL', '0xfffffffeUL', 'SEEK_CUR', '2'),
                                      ('0', '3', 'SEEK_END', '7')]:
        yield '__llseek', f'{high}, {low}, {origin}', create + f'''
            ok=!__llseek(fd,{high},{low},&pos,{origin}) && errno==57 && pos=={result} &&
               lseek64(fd,0,SEEK_CUR)==pos;''' + close
    for call, error in [('-1,0,1,&pos,SEEK_SET', 'EBADF'), ('fd,0,1,&pos,99', 'EINVAL'),
                        ('fd,0xffffffffUL,0xffffffffUL,&pos,SEEK_SET', 'EINVAL')]:
        yield '__llseek', call, create + f'''
            ok=__llseek({call})==-1 && errno=={error} && pos==93 && lseek64(fd,0,SEEK_CUR)==4;''' + close
    yield '__llseek', 'position changes before a failed result store', create + """
        ok=__llseek(fd,0,2,NULL,SEEK_SET)==-1 && errno==EFAULT && lseek64(fd,0,SEEK_CUR)==2;""" + close
    for name, arg, bad, error in [('__statfs64', '"."', '"absent-volume"', 'ENOENT'),
                                  ('__fstatfs64', 'fd', '-1', 'EBADF')]:
        prepare = '''
            int fd=open(".",O_RDONLY|O_DIRECTORY);
            struct statfs64 base, out, old;
            if (fd<0 || fstatfs64(fd,&base)) return 90;
            memset(&out,0xa5,sizeof out); memcpy(&old,&out,sizeof out); errno=57;'''
        yield name, 'exact structure size and live volume', prepare + f'''
            ok=!{name}({arg},sizeof out,&out) && errno==57 && out.f_type==base.f_type &&
               out.f_bsize==base.f_bsize && out.f_bsize>0 && out.f_blocks==base.f_blocks &&
               out.f_bavail<=out.f_bfree && out.f_bfree<=out.f_blocks &&
               !memcmp(&base.f_fsid,&out.f_fsid,sizeof out.f_fsid);''' + close
        yield name, 'null result at valid size', prepare + f"""
            ok={name}({arg},sizeof out,NULL)==-1 && errno==EFAULT;""" + close
        for value, size, expected in [(arg, '0', 'EINVAL'), (arg, 'sizeof out-1', 'EINVAL'),
                                      (arg, 'sizeof out+1', 'EINVAL'), (bad, 'sizeof out', error)]:
            yield name, f'{value}, {size}', prepare + f'''
                ok={name}({value},{size},&out)==-1 && errno=={expected} &&
                   !memcmp(&old,&out,sizeof out);''' + close
