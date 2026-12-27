"""Compare Bionic path configuration, indeterminate limits and error precedence."""


def declarations():
    yield '''#include <fcntl.h>
    #include <unistd.h>
    static int check_limit(int key,long expected,int error,int descriptor) {
        int f=open("query",O_CREAT|O_EXCL|O_RDWR,0600);
        if(f<0) return 0;
        int ok=1;
        if(descriptor) {
            int pipes[2]; int d=open(".",O_RDONLY|O_DIRECTORY);
            if(d<0 || pipe(pipes)) return 0;
            int files[]={d,f,pipes[0],pipes[1]};
            for(int i=0;i<4;i++) {
                errno=73; long result=fpathconf(files[i],key);
                if(errno!=error || (key==_PC_LINK_MAX && i<2 ? result<127 : result!=expected)) ok=0;
            }
            if(close(pipes[0]) || close(pipes[1]) || close(d)) return 0;
        } else {
            errno=73; long dir=pathconf(".",key); int first=errno;
            errno=73; long file=pathconf("query",key);
            ok=first==error && errno==error && dir==file &&
                (key==_PC_LINK_MAX ? file>=127 : file==expected);
        }
        return !close(f) && !unlink("query") && ok;
    }'''


def checks():
    # Directory link limits vary by mount. Check the minimum and require the
    # same mount to agree across names. Pipe descriptors have a separate limit.
    limits = [('FILESIZEBITS', 64), ('LINK_MAX', 127), ('MAX_CANON', 255),
              ('MAX_INPUT', 255), ('NAME_MAX', 255), ('PATH_MAX', 4096),
              ('PIPE_BUF', 4096), ('2_SYMLINKS', 1), ('ALLOC_SIZE_MIN', 4096),
              ('REC_INCR_XFER_SIZE', -1), ('REC_MAX_XFER_SIZE', -1),
              ('REC_MIN_XFER_SIZE', 4096), ('REC_XFER_ALIGN', 4096),
              ('SYMLINK_MAX', -1), ('CHOWN_RESTRICTED', 1), ('NO_TRUNC', 1),
              ('VDISABLE', 0), ('ASYNC_IO', -1), ('PRIO_IO', -1), ('SYNC_IO', -1)]
    for descriptor, name in enumerate(('pathconf', 'fpathconf')):
        for key, value in limits:
            yield name, key, f'ok=check_limit(_PC_{key},{value},73,{descriptor});'
        for key in (-1, 20, 65535):
            yield name, f'unknown {key}', f'ok=check_limit({key},-1,EINVAL,{descriptor});'
    for path, error in [('', 'ENOENT'), ('absent', 'ENOENT'), ('link', 'ENOENT'),
                        ('file/child', 'ENOTDIR'), ('self', 'ELOOP'), ('a' * 256, 'ENAMETOOLONG')]:
        for key in ('_PC_PATH_MAX', '-1'):
            yield 'pathconf', f'{path!r} selector {key}', f'''
                int f=open("file",O_CREAT|O_RDWR,0600);
                if(f>=0 && !close(f) && !symlink("absent","link") && !symlink("self","self")) {{
                    errno=71; long n=pathconf("{path}",{key});
                    ok=n==-1 && errno=={error};
                    if(unlink("link") || unlink("self") || unlink("file")) ok=0;
                }}'''
    yield 'pathconf', 'follow final symlink', '''
        if(!symlink(".","link")) {
            errno=61; ok=pathconf("link",_PC_NAME_MAX)==255 && errno==61;
            if(unlink("link")) ok=0;
        }'''
    yield 'fpathconf', 'unlinked open file and duplicate', '''
        int f=open("data",O_CREAT|O_RDWR,0600), d=dup(f);
        if(f>=0 && d>=0 && !unlink("data") && !close(f)) {
            errno=72; ok=fpathconf(d,_PC_NAME_MAX)==255 && errno==72;
            if(close(d)) ok=0;
        }'''
    for key in ('_PC_NAME_MAX', '-1'):
        yield 'fpathconf', f'closed and negative descriptor {key}', f'''
            int fd=open(".",O_RDONLY);
            if(fd>=0 && !close(fd)) {{
                errno=72; ok=fpathconf(fd,{key})==-1 && errno==EBADF;
                errno=73; ok=ok && fpathconf(-1,{key})==-1 && errno==EBADF;
            }}'''
    yield 'ctermid', 'caller storage and terminator', '''
        char buf[L_ctermid+2]; memset(buf,83,sizeof buf); errno=72;
        ok=ctermid(buf+1)==buf+1 && !strcmp(buf+1,"/dev/tty") && errno==72 &&
           buf[0]==83 && buf[10]==83 && buf[L_ctermid+1]==83;'''
    yield 'ctermid', 'separate library storage', '''
        char buf[L_ctermid]; char *p=ctermid(NULL);
        ok=p && !strcmp(p,"/dev/tty") && ctermid(buf)==buf && p!=buf && !strcmp(p,buf);'''
    for fd, error in [('f', 'ENOTTY'), ('d', 'ENOTTY'), ('p[0]', 'ENOTTY'),
                      ('p[1]', 'ENOTTY'), ('closed', 'EBADF'), ('-1', 'EBADF')]:
        for size in (None, 0, 1, 128):
            name = 'ttyname' if size is None else 'ttyname_r'
            call = (f'ttyname({fd})==NULL' if size is None else
                    f'ttyname_r({fd},out,{size})=={error}')
            yield name, f'{fd} capacity {size}', f'''
                int p[2],f=open("tty",O_CREAT|O_RDWR,0600),d=open(".",O_RDONLY|O_DIRECTORY);
                if(f>=0 && d>=0 && !pipe(p)) {{
                    int closed=dup(f); char out[128],guard[128];
                    memset(out,83,sizeof out); memset(guard,83,sizeof guard);
                    if(closed>=0 && !close(closed)) {{
                        errno=78; ok={call} && errno=={error} && !memcmp(out,guard,sizeof out);
                    }}
                    if(close(p[0]) || close(p[1]) || close(f) || close(d) || unlink("tty")) ok=0;
                }}'''
