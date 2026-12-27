"""Path operations measured in an empty private directory on every target."""


def declarations():
    yield '#include <unistd.h>'
    yield '#include <sys/stat.h>'
    yield '''#ifdef __ANDROID__
extern mode_t __umask_chk(mode_t);
extern char *__getcwd_chk(char *,size_t,size_t);
extern ssize_t __readlink_chk(const char *,char *,size_t,size_t);
#endif
static int put_file(const char *name) {
    FILE *f = fopen(name,"wb");
    return f && fwrite("abcde",1,5,f)==5 && !fclose(f);
}
static int ends_in(const char *s, const char *tail) {
    size_t n = strlen(s), m = strlen(tail);
    return n>=m && !strcmp(s+n-m,tail);
}'''


def checks():
    for op in ('getcwd', '__getcwd_chk'):
        for size in ('sizeof buf', '1', '0'):
            call = f'{op}(buf,{size}' + (',sizeof buf)' if op.startswith('_') else ')')
            expect = ('value==buf && ends_in(buf,"/here")' if size == 'sizeof buf' else
                      '!value && errno==' + ('ERANGE' if size == '1' else 'EINVAL'))
            yield op, f'current directory with capacity {size}', f'''
                char buf[4096];
                if (mkdir("here",0700) || chdir("here")) return 2;
                errno = 0; char *value = {call};
                ok = {expect};
                if (chdir("..") || rmdir("here")) return 3;'''
    yield 'getcwd', 'allocated nested path', '''
        if (mkdir("here",0700) || chdir("./here/./")) return 4;
        char *cwd = getcwd(NULL,0);
        ok = cwd && ends_in(cwd,"/here");
        free(cwd);
        if (chdir("..") || rmdir("here")) return 5;'''
    yield 'chdir', 'relative symlink and parent component', '''
        char path[4096];
        if (mkdir("root",0700) || mkdir("root/child",0700) || symlink("root/child","alias")) return 6;
        ok = !chdir("alias/..") && getcwd(path,sizeof path)==path && ends_in(path,"/root");
        if (chdir("..") || unlink("alias") || rmdir("root/child") || rmdir("root")) return 7;'''
    for op in ('umask', '__umask_chk'):
        for mask in (0, 2, 0o27, 0o77, 0o777):
            yield op, f'mask {mask:03o} before mkdir', f'''
                struct stat s;
                mode_t old = {op}({mask});
                if (mkdir("masked",0777)) return 8;
                ok = {op}(old)=={mask} && !stat("masked",&s) && (s.st_mode&0777)=={511-mask};
                if (rmdir("masked")) return 9;'''
    for mode in (0o700, 0o750, 0o711):
        yield 'mkdir', f'directory mode {mode:03o} and duplicate', f'''
            struct stat s; mode_t old = umask(0);
            ok = !mkdir("dir",{mode}) && !stat("dir",&s) && S_ISDIR(s.st_mode) &&
                 (s.st_mode&0777)=={mode} && mkdir("dir",0700)==-1 && errno==EEXIST;
            umask(old); if (rmdir("dir")) return 10;'''
    for op in ('stat', 'lstat', 'stat64', 'lstat64'):
        for name in ('source', 'copy', 'indirect', 'dangling', 'missing'):
            follows = not op.startswith('l')
            missing = name == 'missing' or (follows and name == 'dangling')
            symbolic = not follows and name in ('indirect', 'dangling')
            expected = ('r==-1 && errno==ENOENT' if missing else
                        'r==0 && S_ISLNK(s.st_mode) && s.st_size==6 && s.st_nlink==1' if symbolic else
                        'r==0 && S_ISREG(s.st_mode) && s.st_size==5 && s.st_nlink==2 && s.st_ino==original.st_ino')
            kind = op.lstrip('l')
            yield op, name, f'''
                struct {kind} s, original;
                if (!put_file("source") || link("source","copy") || symlink("source","indirect") ||
                    symlink("absent","dangling") || {kind}("source",&original)) return 11;
                errno = 0; int r = {op}("{name}",&s); ok = {expected};
                if (unlink("source") || unlink("copy") || unlink("indirect") || unlink("dangling")) return 12;'''
    for op in ('readlink', '__readlink_chk'):
        for size in (0, 1, 5, 6, 9):
            n = min(6, size)
            expected = f'r=={n} && !memcmp(b,"absent",{n})' if n else 'r==-1 && errno==EINVAL'
            extra = ',sizeof b' if op.startswith('_') else ''
            yield op, f'dangling target with capacity {size}', f'''
                if (symlink("absent","alias")) return 13;
                char b[10]; memset(b,65,sizeof b); errno = 0;
                ssize_t r = {op}("alias",b,{size}{extra});
                ok = {expected} && b[{n}]==65;
                if (unlink("alias")) return 14;'''
    for op in ('truncate', 'truncate64'):
        for length in (-1, 0, 2, 5, 11, 256):
            n = 5 if length < 0 else length
            yield op, f'file length {length}', f'''
                if (!put_file("data")) return 15;
                errno=0; int r={op}("data",{length});
                ok = {'r==-1 && errno==EINVAL' if length<0 else 'r==0'};
                FILE *f=fopen("data","rb"); if (!f) return 16;
                for (int i=0;i<{n};i++) if (fgetc(f)!=(i<5 ? 97+i : 0)) ok=0;
                ok = ok && fgetc(f)==EOF && feof(f);
                if (fclose(f) || unlink("data")) return 17;'''
    for mode in (0o600, 0o640, 0o700, 0o755):
        yield 'chmod', f'change through alias to {mode:03o}', f'''
            struct stat s;
            if (!put_file("data") || symlink("data","alias")) return 18;
            ok = !chmod("alias",{mode}) && !stat("data",&s) && (s.st_mode&0777)=={mode} && S_ISREG(s.st_mode);
            if (unlink("data") || unlink("alias")) return 19;'''
    yield 'link', 'unlink original while alias remains', '''
        struct stat s;
        if (!put_file("original")) return 20;
        ok = !link("original","alias") && link("original","alias")==-1 && errno==EEXIST &&
             !unlink("original") && !stat("alias",&s) && s.st_nlink==1 && s.st_size==5;
        if (unlink("alias")) return 21;'''
    yield 'symlink', 'resolve relative to link directory', '''
        struct stat s;
        if (mkdir("nested",0700) || !put_file("data")) return 22;
        ok = !symlink("../data","nested/alias") && !stat("nested/alias",&s) && s.st_size==5 &&
             symlink("other","nested/alias")==-1 && errno==EEXIST;
        if (unlink("nested/alias") || rmdir("nested") || unlink("data")) return 23;'''
    yield 'unlink', 'directory rejected, open stream retained', '''
        if (mkdir("dir",0700) || !put_file("dir/data")) return 24;
        FILE *f=fopen("dir/data","rb"); if (!f) return 25;
        ok = unlink("dir")==-1 && errno==EISDIR && !unlink("dir/data") && fgetc(f)==97 &&
             unlink("dir/data")==-1 && errno==ENOENT;
        if (fclose(f) || rmdir("dir")) return 26;'''
    yield 'rmdir', 'reject nonempty directory and regular file', '''
        if (mkdir("dir",0700) || !put_file("dir/data")) return 27;
        ok = rmdir("dir")==-1 && errno==ENOTEMPTY && rmdir("dir/data")==-1 && errno==ENOTDIR &&
             !unlink("dir/data") && !rmdir("dir") && rmdir("dir")==-1 && errno==ENOENT;'''
    for mode in ('F_OK', 'R_OK', 'W_OK', 'R_OK|W_OK', 'X_OK', '8'):
        expected = 'r==-1 && errno==EINVAL' if mode == '8' else 'r==-1 && errno==EACCES' if mode == 'X_OK' else 'r==0'
        yield 'access', mode, f'''
            if (!put_file("data") || chmod("data",0600)) return 28;
            errno=0; int r=access("data",{mode}); ok={expected};
            if (unlink("data")) return 29;'''
    for op, call, error in [('chdir', 'chdir("data")', 'ENOTDIR'), ('mkdir', 'mkdir("absent/child",0700)', 'ENOENT'),
                          ('link', 'link("absent","copy")', 'ENOENT'), ('access', 'access("absent",F_OK)', 'ENOENT'),
                          ('readlink', 'readlink("data",b,sizeof b)', 'EINVAL'), ('chmod', 'chmod("absent",0600)', 'ENOENT')]:
        yield op, error, f'''
            char b[10]; if (!put_file("data")) return 30;
            errno=0; ok={call}==-1 && errno=={error};
            if (unlink("data")) return 31;'''
