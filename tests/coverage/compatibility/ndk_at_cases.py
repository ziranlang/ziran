"""Descriptor-relative namespace operations and directory stream ownership."""


def declarations():
    yield '''#ifdef __ANDROID__
extern ssize_t __readlinkat_chk(int,const char *,char *,size_t,size_t);
#endif'''


def checks():
    start = '''
        if (mkdir("a",0700) || !put_file("a/data") || symlink("data","a/alias")) return 90;
        int dir=open("a",O_DIRECTORY|O_RDONLY); if (dir<0 || rename("a","d")) return 91;
        char buf[16]="ZZZZZZ";'''
    finish = '''
        if (close(dir) || unlink("d/alias") || unlink("d/data") || rmdir("d")) return 92;'''
    yield 'mkdirat', 'retained directory and existing entry', start + '''
        struct stat info;
        ok=!mkdirat(dir,"child",0700) && !stat("d/child",&info) && S_ISDIR(info.st_mode) &&
           mkdirat(dir,"child",0700)==-1 && errno==EEXIST;
        if (rmdir("d/child")) return 93;''' + finish
    yield 'unlinkat', 'directory flag and file type', start + '''
        if (mkdir("d/child",0700)) return 94;
        ok=unlinkat(dir,"data",AT_REMOVEDIR)==-1 && errno==ENOTDIR &&
           unlinkat(dir,"child",0)==-1 && errno==EISDIR && !unlinkat(dir,"child",AT_REMOVEDIR) &&
           unlinkat(dir,"child",0)==-1 && errno==ENOENT;''' + finish
    yield 'unlinkat', 'remove link and retain target', start + '''
        ok=!unlinkat(dir,"alias",0) && !access("d/data",F_OK) && access("d/alias",F_OK)==-1 && errno==ENOENT;
        if (symlink("data","d/alias")) return 95;''' + finish
    yield 'symlinkat', 'relative payload preserved', start + '''
        ok=!symlinkat("../d/data",dir,"ref") && readlink("d/ref",buf,sizeof buf)==9 &&
           !memcmp(buf,"../d/data",9) && !access("d/ref",F_OK);
        if (unlink("d/ref")) return 96;''' + finish
    for op in ('readlinkat', '__readlinkat_chk'):
        for n in (0, 1, 4, 12):
            extra = ',sizeof buf' if op.startswith('__') else ''
            length = min(n, 4)
            expected = (f'r=={length} && !memcmp(buf,"data",{length}) && buf[{length}]==90'
                        if n else 'r==-1 && errno==EINVAL && buf[0]==90')
            yield op, f'link target with capacity {n}', start + f'''
                errno=0; int r={op}(dir,"alias",buf,{n}{extra}); ok={expected};''' + finish
    for flag in ('0', 'AT_SYMLINK_FOLLOW'):
        kind = 'S_ISREG' if flag != '0' else 'S_ISLNK'
        yield 'linkat', 'link from symlink with ' + flag, start + f'''
            struct stat info;
            ok=!linkat(dir,"alias",AT_FDCWD,"other",{flag}) && !lstat("other",&info) &&
               {kind}(info.st_mode) && info.st_nlink==2;
            if (unlink("other")) return 97;''' + finish
    yield 'renameat', 'move between directories and replace destination', start + '''
        struct stat info;
        if (!put_file("dest") || truncate("dest",2)) return 98;
        ok=!renameat(dir,"data",AT_FDCWD,"dest") && !stat("dest",&info) && info.st_size==5 &&
           renameat(dir,"data",dir,"other")==-1 && errno==ENOENT && !renameat(AT_FDCWD,"dest",dir,"data");''' + finish
    yield 'fchmodat', 'follow link and update target mode', start + '''
        struct stat info;
        ok=!fchmodat(dir,"alias",0640,0) && !stat("d/data",&info) && (info.st_mode&0777)==0640;''' + finish
    for mode in ('F_OK', 'R_OK', 'X_OK'):
        result = 'r==-1 && errno==EACCES' if mode == 'X_OK' else 'r==0'
        yield 'faccessat', 'access via link ' + mode, start + f'''
            errno=0; int r=faccessat(dir,"alias",{mode},0); ok={result};''' + finish
    for suffix in ('', '64'):
        op = 'fstatat' + suffix
        for flags, kind in [('0', 'S_ISREG'), ('AT_SYMLINK_NOFOLLOW', 'S_ISLNK')]:
            yield op, 'metadata with ' + flags, start + f'''
                struct stat{suffix} info;
                ok=!{op}(dir,"alias",&info,{flags}) && {kind}(info.st_mode) && info.st_size=={4 if flags!='0' else 5};''' + finish
        yield op, 'empty path reads open directory', start + f'''
            struct stat{suffix} info;
            ok=!{op}(dir,"",&info,AT_EMPTY_PATH) && S_ISDIR(info.st_mode) &&
               {op}(dir,"",&info,0)==-1 && errno==ENOENT;''' + finish
        yield 'scandirat' + suffix, 'scanned relative to moved directory', start + f'''
            struct dirent{suffix} **list=NULL;
            int n=scandirat{suffix}(dir,".",&list,NULL,alphasort{suffix});
            ok=n==4 && !strcmp(list[2]->d_name,"alias") && !strcmp(list[3]->d_name,"data");
            for (int i=0;i<n;i++) free(list[i]); free(list);''' + finish
    yield 'fdopendir', 'transfer only on success', start + '''
        int file=open("d/data",O_RDONLY); int other=dup(dir);
        if (file<0 || other<0) return 99;
        ok=!fdopendir(file) && errno==ENOTDIR && !close(file);
        DIR *stream=fdopendir(other); if (!stream) return 100;
        ok=ok && dirfd(stream)==other && readdir(stream) && !closedir(stream) && close(other)==-1 && errno==EBADF;''' + finish
    yield 'dirfd', 'open relative to stream and close with it', start + '''
        DIR *stream=opendir("d"); if (!stream) return 101;
        int fd=dirfd(stream); int file=openat(fd,"data",O_RDONLY);
        ok=fd>=0 && file>=0 && !closedir(stream) && fcntl(fd,F_GETFD)==-1 && errno==EBADF && read(file,buf,5)==5;
        if (close(file)) return 102;''' + finish
