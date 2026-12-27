"""Keep all endpoints private. No blocking open waits for another thread."""


def declarations():
    yield '''#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <poll.h>
static int ready(int fd, int events) {
    struct pollfd item={fd,POLLIN|POLLOUT,0};
    return poll(&item,1,0)==(events!=0) && item.revents==events;
}'''


def checks():
    for name in ('mkfifo', 'mkfifoat', 'mknod', 'mknodat'):
        relative = name.endswith('at')
        node = name.startswith('mknod')

        def call(path='channel', mode='0666', fd='base', kind='S_IFIFO'):
            args = [fd] if relative else []
            args.append('"' + path + '"')
            args.extend([kind + '|' + mode, '0'] if node else [mode])
            return f'{name}({", ".join(args)})'

        start = '''
            mode_t old=umask(0027); struct stat st;
            if(mkdir("home",0700))return 90;
            int base=open("home",O_RDONLY|O_DIRECTORY);
            if(base<0 || rename("home","dir") || chdir("dir"))return 91;'''
        end = '''
            if(close(base) || chdir("..") || rmdir("dir"))return 92;
            umask(old);'''
        make = start + f'''
            if({call()})return 93;'''
        remove = '''
            if(unlink("channel"))return 94;''' + end
        yield name, 'type, mask, inode and duplicate', start + f'''
            errno=61;
            ok=!{call()} && errno==61 && !stat("channel",&st) && S_ISFIFO(st.st_mode) &&
               !S_ISREG(st.st_mode) && (st.st_mode&0777)==0640 && st.st_nlink==1 && !st.st_size &&
               {call(mode='0700')}==-1 && errno==EEXIST;
            DIR *d=opendir("."); if(!d)return 95;
            int found=0; struct dirent *ent;
            while((ent=readdir(d))!=NULL)if(!strcmp(ent->d_name,"channel"))
                found=ent->d_type==DT_FIFO && ent->d_ino==st.st_ino;
            ok=ok && found && !closedir(d);''' + remove
        yield name, 'existing dangling link stays intact', start + f'''
            if(symlink("absent","channel"))return 96;
            ok={call()}==-1 && errno==EEXIST && !lstat("channel",&st) &&
               S_ISLNK(st.st_mode) && stat("absent",&st)==-1 && errno==ENOENT;''' + remove
        yield name, 'absent parent and empty name', start + f'''
            ok={call('missing/node')}==-1 && errno==ENOENT && {call('')}==-1 && errno==ENOENT;''' + end
        yield name, 'wrong parent type', make + f'''
            ok={call('channel/node')}==-1 && errno==ENOTDIR;''' + remove
        if relative:
            yield name, 'invalid and non-directory descriptors', make + f'''
                int fd=open("channel",O_NONBLOCK|O_RDONLY); if(fd<0)return 97;
                ok={call('child', fd='-1')}==-1 && errno==EBADF &&
                   {call('child', fd='fd')}==-1 && errno==ENOTDIR && !close(fd);''' + remove
            yield name, 'open directory follows rename outside working directory', start + f'''
                if(chdir(".."))return 98;
                ok=!{call()} && !fstatat(base,"channel",&st,0) && S_ISFIFO(st.st_mode) &&
                   !stat("dir/channel",&st) && stat("channel",&st)==-1 && errno==ENOENT;
                if(chdir("dir"))return 99;''' + remove
        if node:
            for kind in ('0', 'S_IFREG'):
                yield name, 'regular file type ' + kind, start + f'''
                    if({call(kind=kind)})return 100;
                    int fd=open("channel",O_RDWR); char c=0;
                    ok=fd>=0 && write(fd,"x",1)==1 && !lseek(fd,0,SEEK_SET) && read(fd,&c,1)==1 &&
                       c=='x' && !fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_size==1 &&
                       (st.st_mode&0777)==0640 && !close(fd);''' + remove
            yield name, 'reject directory and invalid node types', start + f'''
                ok={call(kind='S_IFDIR')}==-1 && errno==EPERM &&
                   {call(kind='S_IFMT')}==-1 && errno==EINVAL && stat("channel",&st)==-1 && errno==ENOENT;''' + end
        yield name, 'reader, writer, empty queue and final hangup', make + '''
            int flags=O_NONBLOCK; char buf[4]="zzz";
            int orphan=open("channel",O_WRONLY|flags); int error=errno;
            int r=open("channel",O_RDONLY|flags);
            ok=orphan<0 && error==ENXIO && r>=0 && ready(r,0) && read(r,buf,1)==0;
            int w=open("channel",O_WRONLY|flags);
            ok=ok && w>=0 && ready(w,POLLOUT) && read(r,buf,1)==-1 && errno==EAGAIN &&
               write(w,"a\\0b",3)==3 && ready(r,POLLIN) && !close(w) && ready(r,POLLIN|POLLHUP) &&
               read(r,buf,4)==3 && !memcmp(buf,"a\\0b",3) && ready(r,POLLHUP) && read(r,buf,1)==0 && !close(r);''' + remove
        yield name, 'duplicate and independent writers', make + '''
            int r=open("channel",O_RDONLY|O_NONBLOCK),w=open("channel",O_WRONLY|O_NONBLOCK);
            int alias=dup(w),w2=open("channel",O_WRONLY|O_NONBLOCK);char buf[3]={0};
            ok=r>=0 && w>=0 && alias>=0 && w2>=0 && !close(w) && write(alias,"a",1)==1 && !close(alias) &&
               ready(r,POLLIN) && write(w2,"b",1)==1 && read(r,buf,2)==2 && !strcmp(buf,"ab") &&
               ready(r,0) && !close(w2) && ready(r,POLLHUP) && !close(r);''' + remove
        yield name, 'read-write endpoint, queue discarded on last close', make + '''
            int rw=open("channel",O_RDWR|O_CLOEXEC|O_NONBLOCK);char buf[2]={0};
            ok=rw>=0 && fcntl(rw,F_GETFD)==FD_CLOEXEC && ready(rw,POLLOUT) && write(rw,"ab",2)==2 &&
               ready(rw,POLLIN|POLLOUT) && read(rw,buf,1)==1 && buf[0]=='a' &&
               lseek(rw,0,SEEK_SET)==-1 && errno==ESPIPE && !close(rw);
            int fresh=open("channel",O_RDONLY|O_NONBLOCK);
            ok=ok && fresh>=0 && ready(fresh,0) && read(fresh,buf,2)==0 && !close(fresh);''' + remove
        yield name, 'unlink and replacement do not redirect open descriptors', make + f'''
            int rw=open("channel",O_RDWR|O_NONBLOCK); struct stat now;
            if(rw<0 || unlink("channel") || {call()})return 101;
            int fresh=open("channel",O_RDWR|O_NONBLOCK);char c=0;
            ok=fresh>=0 && !fstat(rw,&st) && S_ISFIFO(st.st_mode) && !st.st_nlink &&
               !fstat(fresh,&now) && now.st_nlink==1 && now.st_ino!=st.st_ino &&
               write(rw,"x",1)==1 && read(fresh,&c,1)==-1 && errno==EAGAIN &&
               read(rw,&c,1)==1 && c=='x' && !close(fresh) && !close(rw);''' + remove
        yield name, 'reader opened after hangup waits for a new writer', make + '''
            int first=open("channel",O_RDONLY|O_NONBLOCK),w=open("channel",O_WRONLY|O_NONBLOCK);
            if(first<0 || w<0 || close(w))return 102;
            int second=open("channel",O_RDONLY|O_NONBLOCK);
            ok=second>=0 && ready(first,POLLHUP) && ready(second,0);
            w=open("channel",O_WRONLY|O_NONBLOCK);
            ok=ok && w>=0 && ready(first,0) && ready(second,0) && !close(first) && ready(w,POLLOUT) &&
               !close(w) && ready(second,POLLHUP) && !close(second);''' + remove
        yield name, 'reader follows renamed inode and mode changes', make + '''
            int r=open("channel",O_RDONLY|O_NONBLOCK);char c=0;
            if(r<0 || rename("channel","moved"))return 103;
            int w=open("moved",O_WRONLY|O_NONBLOCK);
            ok=w>=0 && !fchmod(r,0600) && !stat("moved",&st) && S_ISFIFO(st.st_mode) &&
               (st.st_mode&0777)==0600 && write(w,"a",1)==1 && read(r,&c,1)==1 && c=='a' &&
               !close(r) && ready(w,POLLERR|POLLOUT) && !close(w);
            if(unlink("moved"))return 104;''' + end
