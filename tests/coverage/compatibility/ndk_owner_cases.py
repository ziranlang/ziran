"""Ownership changes on private files with the caller's mapped UID and GID."""

START = '''
    if(mkdir("files",0700))return 90;
    int dir=open("files",O_RDONLY|O_DIRECTORY);
    int fd=open("files/data",O_RDWR|O_CREAT|O_EXCL,0600);
    if(dir<0 || fd<0 || write(fd,"ziran",5)!=5 || symlink("data","files/link"))return 91;
    struct stat st; struct statx info;'''
END = '''
    if(close(fd) || close(dir) || unlink("files/link") || unlink("files/data") || rmdir("files"))return 92;'''


def declarations():
    yield '#include <sys/stat.h>'
    yield '#include <unistd.h>'
    yield '#include <fcntl.h>'


def checks():
    for name, args in (('chown', '"files/link",{ids}'), ('lchown', '"files/data",{ids}'),
                       ('fchown', 'fd,{ids}'), ('fchownat', 'dir,"link",{ids},0')):
        for ids in ('geteuid(),getegid()', 'geteuid(),-1', '-1,getegid()', '-1,-1'):
            yield name, 'retain owner and group ' + ids, START + f'''
                if(fchmod(fd,06777))return 93;
                errno=63;
                ok=!{name}({args.format(ids=ids)}) && errno==63 &&
                   !statx(fd,"",AT_EMPTY_PATH,STATX_MODE|STATX_UID|STATX_GID,&info) &&
                   info.stx_uid==geteuid() && info.stx_gid==getegid() && (info.stx_mode&07777)==0777 &&
                   !fstat(fd,&st) && st.st_mode==info.stx_mode && st.st_size==5;''' + END
        for mode, expected in [('06666', '02666'), ('04740', '0740'), ('07777', '01777')]:
            yield name, 'regular mode ' + mode, START + f'''
                if(fchmod(fd,{mode}))return 94;
                ok=!{name}({args.format(ids='-1,-1')}) && !fstat(fd,&st) &&
                   (st.st_mode&07777)=={expected};''' + END
    for name, args in (('lchown', '"broken",-1,-1'), ('fchownat', 'AT_FDCWD,"broken",-1,-1,AT_SYMLINK_NOFOLLOW')):
        yield name, 'do not follow a dangling link', f'''
            if(symlink("missing","broken"))return 95;
            struct stat st; ok=!{name}({args}) && !lstat("broken",&st) && S_ISLNK(st.st_mode) &&
               stat("broken",&st)==-1 && errno==ENOENT;
            if(unlink("broken"))return 96;'''
    yield 'chown', 'follow a dangling link', '''
        if(symlink("missing","broken"))return 97;
        ok=chown("broken",-1,-1)==-1 && errno==ENOENT;
        if(unlink("broken"))return 98;'''
    yield 'lchown', 'missing entry', 'ok=lchown("absent",-1,-1)==-1 && errno==ENOENT;'
    yield 'fchown', 'closed descriptor', 'ok=fchown(-1,-1,-1)==-1 && errno==EBADF;'
    yield 'fchownat', 'invalid flags and descriptor', START + '''
        ok=fchownat(dir,"data",-1,-1,AT_NO_AUTOMOUNT)==-1 && errno==EINVAL &&
           fchownat(-1,"data",-1,-1,0)==-1 && errno==EBADF &&
           fchownat(fd,"data",-1,-1,0)==-1 && errno==ENOTDIR;''' + END
    yield 'fchownat', 'empty path selects the open file', START + '''
        if(fchmod(fd,06777))return 99;
        ok=fchownat(fd,"",-1,-1,0)==-1 && errno==ENOENT &&
           !fchownat(fd,"",-1,-1,AT_EMPTY_PATH) && !fstat(fd,&st) && (st.st_mode&07777)==0777;''' + END
    yield 'fchown', 'retained descriptor after unlink', START + '''
        if(fchmod(fd,06777) || unlink("files/data"))return 100;
        ok=!fchown(fd,geteuid(),-1) && !fstat(fd,&st) && !st.st_nlink && (st.st_mode&07777)==0777;
        if(close(fd) || close(dir) || unlink("files/link") || rmdir("files"))return 101;'''
