"""Unnamed file creation, descriptor lifetime and permanent seals."""


def declarations():
    for header in ('unistd.h', 'fcntl.h', 'sys/stat.h', 'sys/mman.h'):
        yield f'#include <{header}>'


def checks():
    fn='memfd_create'
    for flags,clo,seals in [('0',0,'F_SEAL_SEAL'), ('MFD_ALLOW_SEALING',0,'0'),
                            ('MFD_CLOEXEC',1,'F_SEAL_SEAL'), ('MFD_ALLOW_SEALING|MFD_CLOEXEC',1,'0')]:
        yield fn,'descriptor and initial seals '+flags,f'''
            int fd=memfd_create("",{flags});struct stat s;
            ok=fd>=0 && !fstat(fd,&s) && S_ISREG(s.st_mode) && !s.st_size && !s.st_nlink &&
               (fcntl(fd,F_GETFL)&O_ACCMODE)==O_RDWR && (fcntl(fd,F_GETFD)&FD_CLOEXEC)=={clo} &&
               fcntl(fd,F_GET_SEALS)=={seals} && !close(fd);'''
    yield fn,'identical names give independent anonymous inodes','''
        int a=memfd_create("same/file",0),b=memfd_create("same/file",0);struct stat x,y;char data[8]={0};
        ok=a>=0 && b>=0 && a!=b && write(a,"hello",5)==5 && !read(b,data,5) && !fstat(a,&x) &&
           !fstat(b,&y) && x.st_ino!=y.st_ino && x.st_size==5 && !y.st_size && !close(a) && !close(b);'''
    yield fn,'name size boundary','''
        char name[251];memset(name,'n',250);name[249]=0;int a=memfd_create(name,0);name[249]='n';name[250]=0;
        errno=0;ok=a>=0 && memfd_create(name,0)==-1 && errno==EINVAL && !close(a);'''
    yield fn,'unknown creation flag','''errno=0;ok=memfd_create("invalid",0x10000)==-1 && errno==EINVAL;'''
    start='''int fd=memfd_create("sealed",MFD_ALLOW_SEALING);char out[12]={0};struct stat st;
        if(fd<0 || write(fd,"abcd",4)!=4)return 14;errno=0;'''
    end='''if(close(fd))return 15;'''
    yield fn,'duplicate retains contents and cursor after initial close',start+'''
        int other=dup(fd);ok=other>=0 && !close(fd) && lseek(other,0,SEEK_CUR)==4 && !ftruncate(other,8) &&
           read(other,out,4)==4 && !memcmp(out,"\\0\\0\\0\\0",4) && pread(other,out,4,0)==4 &&
           !memcmp(out,"abcd",4) && !close(other);'''
    yield fn,'reject adding a seal unless requested at creation','''
        int fd=memfd_create("fixed",0);errno=0;ok=fd>=0 && fcntl(fd,F_ADD_SEALS,F_SEAL_GROW)==-1 &&
            errno==EPERM && fcntl(fd,F_GET_SEALS)==F_SEAL_SEAL && !close(fd);'''
    yield fn,'seal set is shared and can be made permanent',start+'''
        int alias=dup(fd);ok=alias>=0 && !fcntl(alias,F_ADD_SEALS,F_SEAL_SHRINK) &&
            !fcntl(fd,F_ADD_SEALS,F_SEAL_SEAL) && fcntl(alias,F_GET_SEALS)==(F_SEAL_SHRINK|F_SEAL_SEAL) &&
            fcntl(fd,F_ADD_SEALS,F_SEAL_WRITE)==-1 && errno==EPERM && !close(alias);'''+end
    yield fn,'invalid seal is rejected atomically',start+'''
        ok=fcntl(fd,F_ADD_SEALS,0x10000|F_SEAL_SEAL)==-1 && errno==EINVAL && !fcntl(fd,F_GET_SEALS);'''+end
    yield fn,'prevent shrink while allowing growth',start+'''
        ok=!fcntl(fd,F_ADD_SEALS,F_SEAL_SHRINK) && ftruncate(fd,1)==-1 && errno==EPERM &&
           !ftruncate(fd,6) && !fstat(fd,&st) && st.st_size==6 && pread(fd,out,6,0)==6 &&
           !memcmp(out,"abcd\\0\\0",6);'''+end
    yield fn,'prevent extension while allowing in-place write and shrink',start+'''
        ok=!fcntl(fd,F_ADD_SEALS,F_SEAL_GROW) && write(fd,"x",1)==-1 && errno==EPERM &&
            ftruncate(fd,5)==-1 && errno==EPERM && pwrite(fd,"z",1,0)==1 && !ftruncate(fd,3) &&
            pread(fd,out,6,0)==3 && !memcmp(out,"zbc",3);'''+end
    yield fn,'write seal blocks positioned and sequential updates',start+'''
        ok=!fcntl(fd,F_ADD_SEALS,F_SEAL_WRITE) && pwrite(fd,"z",1,0)==-1 && errno==EPERM &&
           write(fd,"X",1)==-1 && errno==EPERM && lseek(fd,0,SEEK_CUR)==4 &&
           pread(fd,out,6,0)==4 && !memcmp(out,"abcd",4);'''+end
    yield fn,'write seal and size seals are independent',start+'''
        ok=!fcntl(fd,F_ADD_SEALS,F_SEAL_WRITE) && !ftruncate(fd,3) && !ftruncate(fd,7) &&
           pread(fd,out,8,0)==7 && !memcmp(out,"abc\\0\\0\\0\\0",7);'''+end
    yield fn,'write seal stops a hole punch',start+'''
        ok=!fcntl(fd,F_ADD_SEALS,F_SEAL_WRITE) && fallocate(fd,FALLOC_FL_KEEP_SIZE|FALLOC_FL_PUNCH_HOLE,0,4)==-1 &&
           errno==EPERM && pread(fd,out,4,0)==4 && !memcmp(out,"abcd",4);'''+end
    yield fn,'future write seal permits empty writes and independent resize',start+'''
        ok=!fcntl(fd,F_ADD_SEALS,F_SEAL_FUTURE_WRITE) && !write(fd,"",0) &&
           pwrite(fd,"z",1,0)==-1 && errno==EPERM && !ftruncate(fd,2) &&
           pread(fd,out,4,0)==2 && !memcmp(out,"ab",2);'''+end
    yield fn,'seal execution on executable file freezes content and permissions',start+'''
        ok=!fchmod(fd,0700) && !fcntl(fd,F_ADD_SEALS,F_SEAL_EXEC) &&
            fcntl(fd,F_GET_SEALS)==(F_SEAL_EXEC|F_SEAL_SHRINK|F_SEAL_GROW|F_SEAL_WRITE|F_SEAL_FUTURE_WRITE) &&
            fchmod(fd,0600)==-1 && errno==EPERM && !fchmod(fd,0500) && !fstat(fd,&st) && (st.st_mode&0777)==0500;'''+end
    yield fn,'sealed nonexecutable descriptor permits data changes','''
        int fd=memfd_create("noexec",MFD_NOEXEC_SEAL);struct stat st;errno=0;
        ok=fd>=0 && !fstat(fd,&st) && !(st.st_mode&0111) && fcntl(fd,F_GET_SEALS)==F_SEAL_EXEC &&
            fchmod(fd,0700)==-1 && errno==EPERM && write(fd,"k",1)==1 &&
            !fcntl(fd,F_ADD_SEALS,F_SEAL_WRITE) && !close(fd);'''
    yield fn,'executable flag permits changing mode','''
        int fd=memfd_create("exe",MFD_EXEC);struct stat st;
        ok=fd>=0 && !fstat(fd,&st) && (st.st_mode&0111)==0111 && !fchmod(fd,0600) && !close(fd);'''
    yield fn,'contradictory execution flags','''
        errno=0;ok=memfd_create("invalid",MFD_EXEC|MFD_NOEXEC_SEAL)==-1 && errno==EINVAL;'''
    yield fn,'grow seal rejects crossing EOF without storing a prefix',start+'''
        ok=!fcntl(fd,F_ADD_SEALS,F_SEAL_GROW) && pwrite(fd,"xyz",3,3)==-1 && errno==EPERM &&
            pread(fd,out,5,0)==4 && !memcmp(out,"abcd",4);'''+end
    yield fn,'grow seal blocks reserved space beyond EOF',start+'''
        ok=!fcntl(fd,F_ADD_SEALS,F_SEAL_GROW) && fallocate(fd,0,0,16)==-1 && errno==EPERM &&
            fallocate(fd,FALLOC_FL_KEEP_SIZE,0,16)==-1 && errno==EPERM && !fstat(fd,&st) && st.st_size==4;'''+end
    yield fn,'zero range operation is unsupported on anonymous files',start+'''
        ok=fallocate(fd,FALLOC_FL_ZERO_RANGE,0,3)==-1 && errno==EOPNOTSUPP &&
            pread(fd,out,5,0)==4 && !memcmp(out,"abcd",4);'''+end
    yield fn,'sealed destination rejects pipe splice without consuming input',start+'''
        int p[2];if(pipe2(p,O_NONBLOCK) || write(p[1],"xyz",3)!=3) return 18;
        ok=!fcntl(fd,F_ADD_SEALS,F_SEAL_WRITE) && splice(p[0],NULL,fd,NULL,3,0)==-1 &&
            errno==EPERM && read(p[0],out,3)==3 && !memcmp(out,"xyz",3) && !close(p[0]) && !close(p[1]);'''+end
