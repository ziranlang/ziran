"""Bionic PTY allocation, name buffers, duplicate descriptors and byte transfer."""


def declarations():
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '#include <pty.h>'
    yield '#include <termios.h>'
    yield '#include <sys/ioctl.h>'
    yield '''static int slave_name(const char *text) {
        if (!text || strncmp(text,"/dev/pts/",9) || !text[9]) return 0;
        for (int i=9;text[i];i++) if (text[i]<'0' || text[i]>'9') return 0;
        return 1;
    }'''
    yield '''static int name_buffer(int delta) {
        int fd=getpt(); if (fd<0) return 0;
        char sample[64], buffer[68]; memset(buffer,'!',sizeof buffer);
        if (ptsname_r(fd,sample,sizeof sample) || !slave_name(sample)) { close(fd); return 0; }
        size_t n=strlen(sample), size=delta < -2 ? 0 : n+1+delta;
        errno=EDOM;
        int rc=ptsname_r(fd,buffer+1,size);
        int ok=size<=n ? (rc==ERANGE && errno==ERANGE) : (!rc && errno==EDOM);
        for (size_t i=0;i<sizeof buffer;i++) {
            char expected='!';
            if (i>0 && i<=size && i<=n+1) expected=i==size ? 0 : sample[i-1];
            if (buffer[i]!=expected) ok=0;
        }
        return !close(fd) && ok;
    }'''


def pair(body):
    return '''int master, slave;
        if (!openpty(&master,&slave,NULL,NULL,NULL)) {
            ''' + body + '''
            if (close(master) || close(slave)) ok=0;
        }'''


def checks():
    yield 'getpt', 'master flags, terminal and peer path', '''
        errno=EDOM; int fd=getpt();
        if (fd>=0) {
            ok=errno==EDOM && isatty(fd) && (fcntl(fd,F_GETFL)&(O_ACCMODE|O_NONBLOCK))==O_RDWR &&
               !fcntl(fd,F_GETFD) && slave_name(ptsname(fd));
            if (close(fd)) ok=0;
        }'''
    for flags in ('0', 'O_CLOEXEC', 'O_NONBLOCK', 'O_CLOEXEC|O_NONBLOCK'):
        yield 'posix_openpt', flags, f'''
            int flags=O_RDWR|O_NOCTTY|{flags}; errno=EDOM;
            int fd=posix_openpt(flags);
            if (fd>=0) {{
                ok=errno==EDOM && isatty(fd) && (fcntl(fd,F_GETFL)&(O_ACCMODE|O_NONBLOCK))==
                   (flags&(O_ACCMODE|O_NONBLOCK)) && fcntl(fd,F_GETFD)==((flags&O_CLOEXEC)?FD_CLOEXEC:0);
                if (close(fd)) ok=0;
            }}'''
    yield 'grantpt', 'Bionic also accepts an invalid descriptor', 'errno=EDOM; ok=!grantpt(-1) && errno==EDOM;'
    yield 'grantpt', 'both ends retain their names', pair('''
        errno=EDOM; ok=!grantpt(master) && !grantpt(slave) && errno==EDOM && slave_name(ptsname(master));''')
    yield 'unlockpt', 'open denied before unlock and succeeds after duplicate unlock', '''
        int master=getpt(); char name[64];
        if (master>=0 && !ptsname_r(master,name,sizeof name) && slave_name(name)) {
            int before=open(name,O_RDWR|O_NOCTTY);
            ok=before==-1 && errno==EIO;
            if (before>=0) close(before);
            int other=dup(master); close(master); master=-1; errno=EDOM;
            ok=ok && other>=0 && !unlockpt(other) && !unlockpt(other) && errno==EDOM;
            int slave=open(name,O_RDWR|O_NOCTTY);
            ok=ok && slave>=0 && isatty(slave) && !strcmp(name,ttyname(slave));
            if (slave>=0) close(slave);
            if (other>=0) close(other);
        }
        if (master>=0) close(master);'''
    yield 'unlockpt', 'slave rejected', pair('errno=0; ok=unlockpt(slave)==-1 && errno==ENOTTY;')
    yield 'unlockpt', 'bad descriptor', 'errno=0; ok=unlockpt(-1)==-1 && errno==EBADF;'
    yield 'ptsname', 'master matches slave name', pair('''
        char *p=ptsname(master); ok=slave_name(p) && !strcmp(p,ttyname(slave));''')
    yield 'ptsname', 'slave rejected', pair('errno=0; ok=ptsname(slave)==NULL && errno==ENOTTY;')
    yield 'ptsname', 'bad descriptor', 'errno=0; ok=ptsname(-1)==NULL && errno==ENOTTY;'
    for delta in (-3, -2, -1, 0, 1):
        yield 'ptsname_r', f'buffer delta {delta} (-3 selects zero)', f'ok=name_buffer({delta});'
    yield 'ptsname_r', 'bad descriptor', 'char text[64]; errno=0; ok=ptsname_r(-1,text,64)==ENOTTY && errno==ENOTTY;'
    yield 'openpty', 'name, inherited flags and window size', '''
        struct winsize w={31,93,8,7}, got; char name[64]; int master,slave;
        if (!openpty(&master,&slave,name,NULL,&w)) {
            ok=master!=slave && isatty(master) && isatty(slave) && slave_name(name) &&
               !strcmp(name,ptsname(master)) && !strcmp(name,ttyname(slave)) &&
               !fcntl(master,F_GETFD) && !fcntl(slave,F_GETFD) && !tcgetwinsize(master,&got) &&
               got.ws_row==31 && got.ws_col==93 && got.ws_xpixel==8 && got.ws_ypixel==7;
            close(master); close(slave);
        }'''
    yield 'openpty', 'raw mode and bidirectional bytes including NUL', pair('''
        struct termios t, got; int m,s;
        if (!tcgetattr(slave,&t)) {
            cfmakeraw(&t);
            if (!openpty(&m,&s,NULL,&t,NULL)) {
                unsigned char data[4]={0,10,13,255}, out[4];
                ok=!tcgetattr(s,&got) && !(got.c_lflag&(ICANON|ECHO)) &&
                   write(m,data,4)==4 && read(s,out,4)==4 && !memcmp(out,data,4) &&
                   write(s,data,4)==4 && read(m,out,4)==4 && !memcmp(out,data,4);
                close(m); close(s);
            }
        }''')
