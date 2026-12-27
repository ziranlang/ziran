"""Exercise observable event records on private files, with no timing sleeps."""


def declarations():
    return ('#include <fcntl.h>', '#include <poll.h>', '#include <sys/stat.h>',
            '#include <sys/inotify.h>', '#include <unistd.h>', '''
static int ready(int fd) {
    struct pollfd p={fd,POLLIN,0};
    int count=poll(&p,1,0);
    return count==1 && p.revents==POLLIN ? 1 : count==0 && !p.revents ? 0 : -1;
}
static int empty(int fd) {
    char data[80];
    return ready(fd)==0 && read(fd,data,sizeof data)==-1 && errno==EAGAIN;
}
static int event(int fd, int wd, unsigned mask, const char *name, unsigned *cookie) {
    struct inotify_event e;
    unsigned char buf[272];
    size_t n=name ? (strlen(name)+16)&~15U : 0;
    if (ready(fd)!=1 || read(fd,buf,sizeof e+n)!=(ssize_t)(sizeof e+n)) return 0;
    memcpy(&e,buf,sizeof e);
    if(e.wd!=wd || e.mask!=mask || e.len!=n) return 0;
    if (name && memcmp(buf+sizeof e,name,strlen(name)+1)) return 0;
    if(cookie) {
        if(!e.cookie || (*cookie && *cookie!=e.cookie))return 0;
        *cookie=e.cookie;
    } else if(e.cookie) return 0;
    return 1;
}''')


START = '''
    int q=inotify_init1(IN_NONBLOCK), file;
    if(q<0 || mkdir("watch",0700))return 81;
    file=open("watch/data",O_CREAT|O_RDWR|O_EXCL,0600);
    if(file<0 || close(file))return 82;
    errno=53;'''
END = '''
    if(close(q) || unlink("watch/data") || rmdir("watch"))return 83;'''


def checks():
    for name, flags in (('inotify_init', ''), ('inotify_init1', '0'), ('inotify_init1', 'IN_CLOEXEC'),
                        ('inotify_init1', 'IN_NONBLOCK'), ('inotify_init1', 'IN_NONBLOCK|IN_CLOEXEC')):
        yield name, 'initial descriptor flags ' + (flags or 'default'), f'''
            errno=52; int q={name}({flags});
            ok=q>=0 && errno==52 && fcntl(q,F_GETFD)=={'FD_CLOEXEC' if 'CLOEXEC' in flags else '0'} &&
               (fcntl(q,F_GETFL)&(O_ACCMODE|O_NONBLOCK))=={'O_NONBLOCK' if 'NONBLOCK' in flags else '0'} &&
               ready(q)==0;
            if(q>=0 && close(q))return 84;'''
    yield 'inotify_init', 'independent queues on the same directory', START + '''
        int a=inotify_init(); if(a<0)return 85;
        int w=inotify_add_watch(a,"watch",IN_CREATE);
        int b=inotify_add_watch(q,"watch",IN_DELETE);
        if(mkdir("watch/sub",0700))return 86;
        ok=w>0 && b>0 && event(a,w,IN_CREATE|IN_ISDIR,"sub",NULL) && empty(q);
        if(rmdir("watch/sub"))return 87;
        ok=ok && ready(a)==0 && event(q,b,IN_DELETE|IN_ISDIR,"sub",NULL) && empty(q);
        if(close(a))return 88;''' + END
    for flags in ('O_APPEND', 'O_CREAT', 'IN_NONBLOCK|O_WRONLY', '-1'):
        yield 'inotify_init1', 'reject ' + flags, f'''
            int q=inotify_init1({flags});ok=q==-1 && errno==EINVAL;
            if(q>=0 && close(q))return 89;'''
    for fd, path, mask, error in (
            ('-1', 'watch', 'IN_CREATE', 'EBADF'), ('q', 'watch', '0', 'EINVAL'),
            ('q', 'watch', '0x100000', 'EINVAL'), ('q', 'watch', 'IN_MASK_ADD|IN_MASK_CREATE|IN_OPEN', 'EINVAL'),
            ('q', 'watch/data', 'IN_OPEN|IN_ONLYDIR', 'ENOTDIR'),
            ('q', 'watch/missing', 'IN_OPEN', 'ENOENT'), ('q', '', 'IN_OPEN', 'ENOENT'),
            ('q', 'watch/data/name', 'IN_OPEN', 'ENOTDIR')):
        yield 'inotify_add_watch', f'reject {fd} {path} {mask}', START + f'''
            ok=inotify_add_watch({fd},"{path}",{mask})==-1 && errno=={error} && empty(q);''' + END
    for mask in ('IN_ONLYDIR', 'IN_IGNORED', 'IN_ONESHOT', 'IN_MASK_ADD', 'IN_Q_OVERFLOW'):
        yield 'inotify_add_watch', 'watch without ordinary events ' + mask, START + f'''
            int w=inotify_add_watch(q,"watch",{mask});
            if(mkdir("watch/sub",0700) || rmdir("watch/sub"))return 108;
            ok=w>0 && empty(q) && !inotify_rm_watch(q,w) && event(q,w,IN_IGNORED,NULL,NULL) && empty(q);''' + END
    yield 'inotify_add_watch', 'exclusive watch creation does not replace mask', START + '''
        int w=inotify_add_watch(q,"watch",IN_CREATE|IN_MASK_CREATE);
        ok=w>0 && inotify_add_watch(q,"watch",IN_DELETE|IN_MASK_CREATE)==-1 && errno==EEXIST;
        if(mkdir("watch/sub",0700) || rmdir("watch/sub"))return 109;
        ok=ok && event(q,w,IN_CREATE|IN_ISDIR,"sub",NULL) && empty(q);''' + END
    for fn, args in (('inotify_add_watch', '"watch",IN_OPEN'), ('inotify_rm_watch', '42')):
        yield fn, 'ordinary descriptor', START + f'''
            file=open("watch/data",O_RDONLY); if(file<0)return 90;
            ok={fn}(file,{args})==-1 && errno==EINVAL;
            if(close(file))return 91;''' + END
    for fd, wd, error in (('-1', '1', 'EBADF'), ('q', '0', 'EINVAL'), ('q', '-1', 'EINVAL'), ('q', '17', 'EINVAL')):
        yield 'inotify_rm_watch', f'reject {fd} {wd}', START + f'''
            ok=inotify_rm_watch({fd},{wd})==-1 && errno=={error} && empty(q);''' + END
    yield 'inotify_rm_watch', 'last duplicate keeps queued records', START + '''
        int a=dup(q), w=inotify_add_watch(q,"watch",IN_CREATE);
        if(a<0 || w<0 || close(q) || mkdir("watch/sub",0700))return 92;
        q=a; errno=47;
        ok=!inotify_rm_watch(q,w) && errno==47 && inotify_rm_watch(q,w)==-1 && errno==EINVAL &&
           event(q,w,IN_CREATE|IN_ISDIR,"sub",NULL) && event(q,w,IN_IGNORED,NULL,NULL) && empty(q);
        if(rmdir("watch/sub"))return 93;
        ok=ok && empty(q);''' + END
    yield 'inotify_rm_watch', 'removal and re-add have distinct identities', START + '''
        int w=inotify_add_watch(q,"watch",IN_CREATE);
        if(w<0 || inotify_rm_watch(q,w))return 94;
        int b=inotify_add_watch(q,"watch",IN_CREATE);
        if(mkdir("watch/sub",0700) || rmdir("watch/sub"))return 95;
        ok=b>0 && b!=w && event(q,w,IN_IGNORED,NULL,NULL) && event(q,b,IN_CREATE|IN_ISDIR,"sub",NULL) && empty(q);''' + END
    for add in (True, False):
        yield 'inotify_add_watch', 'extend mask' if add else 'replace mask', START + f'''
            int w=inotify_add_watch(q,"watch",IN_CREATE|IN_ONLYDIR);
            int b=inotify_add_watch(q,"./watch",IN_DELETE{'|IN_MASK_ADD' if add else ''});
            if(mkdir("watch/sub",0700) || rmdir("watch/sub"))return 96;
            ok=b==w && w>0 && {'event(q,w,IN_CREATE|IN_ISDIR,"sub",NULL) &&' if add else ''}
               event(q,w,IN_DELETE|IN_ISDIR,"sub",NULL) && empty(q);''' + END
    yield 'inotify_add_watch', 'one shot removal', START + '''
        int w=inotify_add_watch(q,"watch",IN_CREATE|IN_DELETE|IN_ONESHOT);
        if(mkdir("watch/sub",0700) || rmdir("watch/sub"))return 97;
        ok=w>0 && event(q,w,IN_CREATE|IN_ISDIR,"sub",NULL) && event(q,w,IN_IGNORED,NULL,NULL) &&
           empty(q) && inotify_rm_watch(q,w)==-1 && errno==EINVAL;''' + END
    for name in ('a', '123456789abcdef', '123456789abcdefg', '123456789abcdefg123456789abcdefg'):
        yield 'inotify_add_watch', 'short buffer preserves padded name ' + name, START + f'''
            int w=inotify_add_watch(q,"watch",IN_CREATE);
            if(mkdir("watch/{name}",0700) || rmdir("watch/{name}"))return 98;
            char buf[128];
            ok=w>0 && read(q,buf,sizeof(struct inotify_event)+{len(name)})==-1 && errno==EINVAL &&
               event(q,w,IN_CREATE|IN_ISDIR,"{name}",NULL) && empty(q);''' + END
    yield 'inotify_add_watch', 'pair of moves and retained file watch', START + '''
        int a=inotify_add_watch(q,"watch",IN_MOVE), b=inotify_add_watch(q,"watch/data",IN_MOVE_SELF|IN_OPEN);
        if(rename("watch/data","watch/new"))return 99;
        file=open("watch/new",O_RDONLY); if(file<0 || close(file))return 100;
        unsigned cookie=0;
        ok=a>0 && b>0 && a!=b && event(q,a,IN_MOVED_FROM,"data",&cookie) && event(q,a,IN_MOVED_TO,"new",&cookie) &&
           event(q,b,IN_MOVE_SELF,NULL,NULL) && event(q,b,IN_OPEN,NULL,NULL) && empty(q);
        if(rename("watch/new","watch/data"))return 101;''' + END
    yield 'inotify_add_watch', 'coalesced writes and separate reads', START + '''
        int w=inotify_add_watch(q,"watch",IN_MODIFY|IN_ACCESS|IN_OPEN|IN_CLOSE);
        if(w<0 || errno!=53)return 102;
        file=open("watch/data",O_RDWR);char c;
        if(file<0 || write(file,"1",1)!=1 || write(file,"2",1)!=1 || pread(file,&c,1,0)!=1 || close(file))return 103;
        ok=event(q,w,IN_OPEN,"data",NULL) && event(q,w,IN_MODIFY,"data",NULL) &&
           event(q,w,IN_ACCESS,"data",NULL) && event(q,w,IN_CLOSE_WRITE,"data",NULL) && empty(q);''' + END
    yield 'inotify_add_watch', 'delete watched inode', START + '''
        int w=inotify_add_watch(q,"watch/data",IN_DELETE_SELF);
        if(unlink("watch/data"))return 104;
        ok=w>0 && event(q,w,IN_DELETE_SELF,NULL,NULL) && event(q,w,IN_IGNORED,NULL,NULL) && empty(q);
        file=creat("watch/data",0600); if(file<0 || close(file))return 105;''' + END
    yield 'inotify_add_watch', 'read multiple records and follow a symbolic link', START + '''
        if(symlink("data","watch/link"))return 106;
        int w=inotify_add_watch(q,"watch/link",IN_OPEN|IN_CLOSE_NOWRITE|IN_ATTRIB);
        int b=inotify_add_watch(q,"watch/data",IN_OPEN|IN_CLOSE_NOWRITE|IN_ATTRIB);
        file=open("watch/data",O_RDONLY); if(file<0 || fchmod(file,0644) || close(file) || unlink("watch/link"))return 107;
        struct inotify_event e; char buf[3*sizeof e];
        ok=w>0 && w==b && read(q,buf,sizeof buf)==sizeof buf && empty(q);
        if(ok){
            memcpy(&e,buf,sizeof e); ok=e.wd==w && e.mask==IN_OPEN;
            memcpy(&e,buf+sizeof e,sizeof e); ok=ok && e.wd==w && e.mask==IN_ATTRIB;
            memcpy(&e,buf+2*sizeof e,sizeof e); ok=ok && e.wd==w && e.mask==IN_CLOSE_NOWRITE;
        }''' + END
    yield 'inotify_add_watch', 'watch symbolic link separately', START + '''
        if(symlink("data","watch/link"))return 110;
        int w=inotify_add_watch(q,"watch/link",IN_OPEN|IN_DONT_FOLLOW|IN_DELETE_SELF);
        int b=inotify_add_watch(q,"watch/data",IN_OPEN);
        file=open("watch/link",O_RDONLY); if(file<0 || close(file) || unlink("watch/link"))return 111;
        ok=w>0 && b>0 && w!=b && event(q,b,IN_OPEN,NULL,NULL) && event(q,w,IN_DELETE_SELF,NULL,NULL) &&
            event(q,w,IN_IGNORED,NULL,NULL) && empty(q);''' + END
    yield 'inotify_add_watch', 'unlink keeps watch until final close', START + '''
        int w=inotify_add_watch(q,"watch/data",IN_DELETE_SELF|IN_CLOSE|IN_MODIFY);
        file=open("watch/data",O_WRONLY); int alias=dup(file);
        if(file<0 || alias<0 || unlink("watch/data") || close(file))return 112;
        ok=w>0 && empty(q) && write(alias,"z",1)==1 && event(q,w,IN_MODIFY,NULL,NULL) && empty(q);
        if(close(alias))return 113;
        ok=ok && event(q,w,IN_CLOSE_WRITE,NULL,NULL) && event(q,w,IN_DELETE_SELF,NULL,NULL) &&
            event(q,w,IN_IGNORED,NULL,NULL) && empty(q);
        file=creat("watch/data",0600); if(file<0 || close(file))return 114;''' + END
