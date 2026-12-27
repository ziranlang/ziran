"""Temporary names and System V IPC file keys on Android's libc."""


def declarations():
    yield '''#include <sys/ipc.h>
    #include <sys/stat.h>
    #include <unistd.h>
    #ifdef __ANDROID__
    #pragma clang diagnostic ignored "-Wdeprecated-declarations"
    #endif
    static int unused_name(const char *s, const char *prefix, unsigned n) {
        if (!s || strncmp(s,prefix,strlen(prefix))) return 0;
        const char *tail=s+strlen(prefix);
        if (strlen(tail)!=n) return 0;
        for (unsigned i=0;i<n;i++) {
            char c=tail[i];
            if (!((c>='0' && c<='9') || (c>='A' && c<='Z') || (c>='a' && c<='z'))) return 0;
        }
        return access(s,F_OK)==-1 && errno==ENOENT;
    }
    static int new_file(void) {
        FILE *f=fopen("key-file","wb");
        return f && !fclose(f);
    }'''


def checks():
    for pattern in ('', 'name', 'XXXXX', 'preXXXXX', 'aXXXXXX.tmp', 'nameXXXXXX/'):
        yield 'mktemp', f'invalid template {pattern!r}', f'''
            char buf[]="{pattern}"; errno=0;
            ok=!mktemp(buf) && errno==EINVAL && !strcmp(buf,"{pattern}");'''
    for prefix, n in [('', 6), ('./a', 6), ('p', 12), ('missing/file', 8), ('.', 7)]:
        yield 'mktemp', f'{n} suffix bytes after {prefix!r}', f'''
            char buf[]="{prefix}{'X'*n}"; errno=0;
            ok=mktemp(buf)==buf && errno==ENOENT && unused_name(buf,"{prefix}",{n});'''
    yield 'mktemp', 'non-directory component', '''
        if (!new_file()) return 1;
        char buf[]="key-file/tXXXXXX"; errno=0;
        ok=!mktemp(buf) && errno==ENOTDIR && !strncmp(buf,"key-file/t",10);
        if (unlink("key-file")) return 2;'''
    for env, directory, prefix, start, n in [
            (None, '"."', '"abc"', './abc', 10), (None, '"./"', '""', './/', 10),
            (None, 'NULL', 'NULL', '/data/local/tmp/tempnam.', 10),
            (None, '"."', 'NULL', './tempnam.', 10), (None, '"missing"', '"x"', 'missing/x', 10),
            ('sub', '"."', '"abcdefghi"', 'sub/abcdefghi', 10),
            ('sub', 'NULL', '"xxxXXX"', 'sub/xxx', 13), ('sub', '"."', '"Z/X"', 'sub/Z/', 11),
            ('sub/', 'NULL', '"-"', 'sub//-', 10)]:
        setup = 'unsetenv("TMPDIR")' if env is None else f'setenv("TMPDIR","{env}",1)'
        yield 'tempnam', f'TMPDIR={env!r} dir={directory} prefix={prefix}', f'''
            if ({setup}) return 3;
            errno=0; char *p=tempnam({directory},{prefix});
            ok=errno==ENOENT && unused_name(p,"{start}",{n}); free(p);'''
    yield 'tempnam', 'non-directory component', '''
        if (unsetenv("TMPDIR") || !new_file()) return 4;
        errno=0; char *p=tempnam("key-file","abc");
        ok=!p && errno==ENOTDIR; free(p);
        if (unlink("key-file")) return 5;'''
    for project in (-3, 0, 1, 255, 256, 0x12ab):
        yield 'ftok', f'project {project}', f'''
            struct stat st; if (!new_file() || stat("key-file",&st)) return 6;
            unsigned expected=((unsigned){project}<<24) | (((unsigned)st.st_dev&255)<<16) |
                              ((unsigned)st.st_ino&65535);
            errno=73; key_t key=ftok("key-file",{project});
            ok=errno==73 && sizeof(key)==4 && (unsigned)key==expected;
            if (unlink("key-file")) return 7;'''
    yield 'ftok', 'relative paths and symbolic links identify the target', '''
        if (!new_file() || symlink("key-file","key-link")) return 8;
        key_t k=ftok("./key-file",23);
        ok=k!=(key_t)-1 && ftok("key-link",23)==k && ftok("key-file",24)!=k;
        if (unlink("key-link") || unlink("key-file")) return 9;'''
    yield 'ftok', 'missing file', '''
        errno=0; ok=ftok("missing",1)==(key_t)-1 && errno==ENOENT;'''
    yield 'ftok', 'non-directory component', '''
        if (!new_file()) return 10;
        errno=0; ok=ftok("key-file/name",1)==(key_t)-1 && errno==ENOTDIR;
        if (unlink("key-file")) return 11;'''
