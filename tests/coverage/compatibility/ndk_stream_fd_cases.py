"""Descriptor ownership, offset sharing, stream locks and formatted descriptor output."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <stdarg.h>'
    yield '''static int forwarded(int fd, const char *fmt, ...) {
        va_list args; va_start(args,fmt);
        int n=vdprintf(fd,fmt,args);
        va_end(args); return n;
    }'''


def checks():
    create = '''int fd=open("stream",O_CREAT|O_EXCL|O_RDWR,0600);
        if(fd<0 || unlink("stream")) return 30;
        char buf[32]={0};'''
    for name, func in [('dprintf', 'dprintf'), ('vdprintf', 'forwarded')]:
        yield name, 'padding, embedded NUL and mixed arguments', create + f'''
            ok={func}(fd,"%04d:%c:%s:%x",-2,0,"ab",255u)==12 && lseek(fd,0,SEEK_CUR)==12 &&
               pread(fd,buf,12,0)==12 && !memcmp(buf,"-002:\\0:ab:ff",12) && !close(fd);'''
        yield name, 'invalid descriptor', f'errno=0; ok={func}(-1,"%s","x")==-1 && errno==EBADF;'
        yield name, 'pipe write leaves descriptor open', f'''
            int p[2]; if(pipe(p)) return 31;
            char b[8]={{0}}; ok={func}(p[1],"%s %d","p",42)==4 && write(p[1],"!",1)==1 &&
                !close(p[1]) && read(p[0],b,8)==5 && !strcmp(b,"p 42!") && !close(p[0]);'''
    for name in ('fileno', 'fileno_unlocked'):
        yield name, 'standard channels', f'ok={name}(stdin)==0 && {name}(stdout)==1 && {name}(stderr)==2;'
        yield name, 'temporary file shares offset and closes descriptor', f'''
            FILE *f=tmpfile(); if(!f) return 32; int fd={name}(f); char buf[8]={{0}};
            ok=fd>=3 && fileno(f)==fd && fputs("abcd",f)>=0 && !fflush(f) && lseek(fd,0,SEEK_CUR)==4 &&
               !fseek(f,1,SEEK_SET) && read(fd,buf,2)==2 && !strcmp(buf,"bc") && ftell(f)==3 &&
               !fclose(f) && fcntl(fd,F_GETFD)==-1 && errno==EBADF;'''
        yield name, 'buffer-only stream has no descriptor', f'''
            char buf[8]="ab"; FILE *f=fmemopen(buf,8,"r"); if(!f) return 33;
            errno=0; ok={name}(f)==-1 && errno==EBADF && !fclose(f);'''
        yield name, 'named file after unlink with independent duplicate', f'''
            FILE *f=fopen("named","w+"); if(!f || unlink("named")) return 34;
            if(fputs("one",f)<0 || fflush(f)) return 35;
            int fd={name}(f), saved=dup(fd); char buf[8]={{0}};
            ok=saved>=0 && write(fd,"two",3)==3 && !fclose(f) && pread(saved,buf,8,0)==6 &&
               !strcmp(buf,"onetwo") && !close(saved);'''
    yield 'fdopen', 'adopt existing offset, read back and close', create + '''
        if(write(fd,"abcd",4)!=4 || lseek(fd,1,SEEK_SET)!=1) return 36;
        FILE *f=fdopen(fd,"r+"); if(!f) return 37;
        ok=fileno(f)==fd && ftell(f)==1 && fgetc(f)=='b' && !fseek(f,1,SEEK_CUR) &&
           fputc('z',f)=='z' && !fflush(f) && pread(fd,buf,4,0)==4 && !strcmp(buf,"abcz") &&
           !fclose(f) && fcntl(fd,F_GETFD)==-1 && errno==EBADF;'''
    yield 'fdopen', 'write mode does not truncate', create + '''
        if(write(fd,"abcd",4)!=4 || lseek(fd,0,SEEK_SET)) return 38;
        FILE *f=fdopen(fd,"w"); if(!f) return 39;
        ok=fputc('X',f)=='X' && !fflush(f) && pread(fd,buf,4,0)==4 && !strcmp(buf,"Xbcd") && !fclose(f);'''
    yield 'fdopen', 'appends after backward seek', create + '''
        if(write(fd,"ab",2)!=2) return 40;
        FILE *f=fdopen(fd,"a+"); if(!f) return 41;
        ok=!fseek(f,0,SEEK_SET) && fputc('X',f)=='X' && !fflush(f) && pread(fd,buf,4,0)==3 &&
           !strcmp(buf,"abX") && !fclose(f);'''
    yield 'fdopen', 'read and write ends of a pipe', '''
        int p[2]; if(pipe(p)) return 42;
        FILE *r=fdopen(p[0],"r"), *w=fdopen(p[1],"w"); if(!r || !w) return 43;
        char buf[8]={0};
        ok=fputs("pipe",w)>=0 && !fclose(w) && fread(buf,1,8,r)==4 && !strcmp(buf,"pipe") &&
           feof(r) && !ferror(r) && !fclose(r);'''
    yield 'fdopen', 'invalid mode preserves descriptor', create + '''
        errno=0; ok=!fdopen(fd,"q") && errno==EINVAL && fcntl(fd,F_GETFD)==0 && !close(fd);'''
    yield 'fdopen', 'bad descriptor', 'errno=0; ok=!fdopen(-1,"r") && errno==EBADF;'
    yield 'fdopen', 'incompatible mode preserves descriptor', '''
        int p[2]; if(pipe(p)) return 44;
        errno=0; ok=!fdopen(p[0],"w") && errno==EINVAL && !close(p[0]) && !close(p[1]);'''
    for name in ('flockfile', 'ftrylockfile', 'funlockfile'):
        yield name, 'recursive acquisition and unlocked I/O', '''
            FILE *f=tmpfile(); if(!f) return 45;
            flockfile(f); if(ftrylockfile(f)) return 46;
            ok=putc_unlocked('A',f)=='A'; funlockfile(f); funlockfile(f);
            rewind(f); if(ftrylockfile(f)) return 47;
            ok=ok && getc_unlocked(f)=='A'; funlockfile(f); if(fclose(f)) return 48;'''
    for name, func in [('dprintf', 'dprintf'), ('vdprintf', 'forwarded')]:
        yield name, 'maximum signed descriptor', f'errno=0; ok={func}(2147483647,"hi")==-1 && errno==EBADF;'
        yield name, 'write to read-only descriptor', f'''
            int p[2]; if(pipe(p)) return 49;
            errno=0; ok={func}(p[0],"hello")==-1 && errno==EBADF && !close(p[0]) && !close(p[1]);'''
