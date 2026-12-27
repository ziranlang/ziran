"""Timestamp updates through paths, links and descriptors."""


def declarations():
    yield '#include <utime.h>'
    yield '#include <sys/time.h>'


def checks():
    start = '''
        if (mkdir("ts",0700) || !put_file("ts/data") || symlink("data","ts/link")) return 103;
        int dir=open("ts",O_DIRECTORY|O_RDONLY), fd=open("ts/data",O_RDWR);
        if (dir<0 || fd<0) return 104;
        struct stat info;'''
    finish = '''
        if (close(fd) || close(dir) || unlink("ts/link") || unlink("ts/data") || rmdir("ts")) return 105;'''
    yield 'utime', 'exact seconds through symlink', start + '''
        struct utimbuf pair={123456789,987654321};
        ok=!utime("ts/link",&pair) && !fstat(fd,&info) && info.st_atime==123456789 &&
           info.st_mtime==987654321 && !info.st_atim.tv_nsec && !info.st_mtim.tv_nsec;''' + finish
    yield 'utime', 'missing path', 'errno=0; ok=utime("absent",NULL)==-1 && errno==ENOENT;'
    for name, path in [('utimes', '"ts/link"'), ('lutimes', '"ts/link"'), ('futimes', 'fd'), ('futimesat', 'dir,"link"')]:
        lookup = 'lstat("ts/link",&info)' if name == 'lutimes' else 'fstat(fd,&info)'
        call = f'{name}({path},pair)'
        for usec in (0, 123456, 999999):
            yield name, f'microseconds {usec}', start + f'''
                struct timeval pair[2]={{{{123456789,{usec}}},{{987654321,1}}}};
                ok=!{call} && !{lookup} && info.st_atime==123456789 && info.st_mtime==987654321 &&
                   info.st_atim.tv_nsec=={usec*1000} && info.st_mtim.tv_nsec==1000;''' + finish
        for usec in (-1, 1000000):
            yield name, f'invalid microseconds {usec}', start + f'''
                struct timeval pair[2]={{{{123456789,0}},{{987654321,{usec}}}}};
                errno=0; ok={call}==-1 && errno==EINVAL;''' + finish
    for name, call in [('futimens', 'futimens(fd,pair)'), ('utimensat', 'utimensat(dir,"link",pair,0)')]:
        for ns in (0, 1, 999999999):
            yield name, f'nanoseconds {ns}', start + f'''
                struct timespec pair[2]={{{{123456789,{ns}}},{{987654321,987654321}}}};
                ok=!{call} && !fstat(fd,&info) && info.st_atime==123456789 && info.st_mtime==987654321 &&
                   info.st_atim.tv_nsec=={ns} && info.st_mtim.tv_nsec==987654321;''' + finish
        for ns in (-1, 1000000000):
            yield name, f'reject {ns} without changing first timestamp', start + f'''
                struct timespec pair[2]={{{{123456789,7}},{{987654321,{ns}}}}};
                if (fstat(fd,&info)) return 106;
                long previous=info.st_atime;
                errno=0; ok={call}==-1 && errno==EINVAL && !fstat(fd,&info) && info.st_atime==previous;''' + finish
        yield name, 'omit access time and set modification time to now', start + f'''
            struct timespec pair[2]={{{{123456789,7}},{{987654321,9}}}};
            if ({call}) return 107;
            pair[0].tv_nsec=UTIME_OMIT; pair[1].tv_nsec=UTIME_NOW;
            ok=!{call} && !fstat(fd,&info) && info.st_atime==123456789 && info.st_atim.tv_nsec==7 &&
               info.st_mtime>987654321;''' + finish
    yield 'utimensat', 'link timestamps without changing target', start + '''
        struct timespec pair[2]={{123456789,7},{987654321,9}};
        ok=!utimensat(dir,"link",pair,AT_SYMLINK_NOFOLLOW) && !lstat("ts/link",&info) &&
           info.st_mtime==987654321 && info.st_mtim.tv_nsec==9 && !fstat(fd,&info) && info.st_mtime!=987654321;''' + finish
