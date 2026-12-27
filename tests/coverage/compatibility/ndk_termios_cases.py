"""Run terminal operations only on detached pairs opened by the probe."""

from ndk_pty_cases import pair


def declarations():
    yield '''static int window_check(int from, int to, int n) {
        struct winsize w={n,117,23,39}, got;
        errno=EDOM;
        return !tcsetwinsize(from,&w) && errno==EDOM && !tcgetwinsize(to,&got) && errno==EDOM &&
               got.ws_row==n && got.ws_col==117 && got.ws_xpixel==23 && got.ws_ypixel==39;
    }'''


def checks():
    yield 'tcgetattr', 'kernel defaults agree across both ends', pair('''
        struct termios a,b; errno=EDOM;
        ok=!tcgetattr(master,&a) && !tcgetattr(slave,&b) && errno==EDOM &&
           (a.c_lflag&ICANON) && (a.c_lflag&ECHO) && a.c_iflag==b.c_iflag && a.c_oflag==b.c_oflag &&
           a.c_cflag==b.c_cflag && a.c_lflag==b.c_lflag && !memcmp(a.c_cc,b.c_cc,NCCS);''')
    for mode in ('TCSANOW', 'TCSADRAIN', 'TCSAFLUSH'):
        yield 'tcsetattr', f'{mode} raw settings and speed', pair(f'''
            struct termios t, got;
            if (!tcgetattr(slave,&t)) {{
                cfmakeraw(&t); t.c_cc[VMIN]=3; t.c_cc[VTIME]=7; cfsetspeed(&t,B38400);
                errno=EDOM;
                ok=!tcsetattr(slave,{mode},&t) && errno==EDOM && !tcgetattr(master,&got) &&
                   got.c_cc[VMIN]==3 && got.c_cc[VTIME]==7 && !(got.c_lflag&(ICANON|ECHO|ISIG)) &&
                   !(got.c_oflag&OPOST) && cfgetospeed(&got)==B38400;
            }}''')
    for mode in (-1, 3):
        yield 'tcsetattr', f'invalid action {mode}', pair(f'''
            struct termios t; if (!tcgetattr(slave,&t)) {{
                errno=0; ok=tcsetattr(slave,{mode},&t)==-1 && errno==EINVAL;
            }}''')
    for fd in ('master', 'slave'):
        other = 'master' if fd == 'slave' else 'slave'
        yield 'tcgetwinsize', 'new ' + fd, pair(f'''
            struct winsize w; memset(&w,1,sizeof w); errno=EDOM;
            ok=!tcgetwinsize({fd},&w) && errno==EDOM && !w.ws_row && !w.ws_col && !w.ws_xpixel && !w.ws_ypixel;''')
        yield 'tcsetwinsize', 'set on ' + fd, pair(f'''
            ok=window_check({fd},{other},23) && window_check({fd},{other},65535);''')
        yield 'tcdrain', 'empty queue on ' + fd, pair(f'errno=EDOM; ok=!tcdrain({fd}) && errno==EDOM;')
        yield 'tcsendbreak', 'send on ' + fd, pair(f'errno=EDOM; ok=!tcsendbreak({fd},0) && errno==EDOM;')
        yield 'tcgetsid', 'no controlling session on ' + fd, pair(f'errno=0; ok=tcgetsid({fd})==-1 && errno==ENOTTY;')
    yield 'tcgetpgrp', 'master without a foreground group', pair('errno=EDOM; ok=!tcgetpgrp(master) && errno==EDOM;')
    yield 'tcgetpgrp', 'slave is not a controlling terminal', pair('errno=0; ok=tcgetpgrp(slave)==-1 && errno==ENOTTY;')
    yield 'tcflow', 'stop and resume output', pair('''
        errno=EDOM; ok=!tcflow(slave,TCOOFF) && !tcflow(slave,TCOON) && errno==EDOM &&
                       write(slave,"z",1)==1;
        char c; ok=ok && read(master,&c,1)==1 && c=='z';''')
    yield 'tcflow', 'transmit stop and start control bytes', pair('''
        unsigned char value=0;
        ok=!tcflow(slave,TCIOFF) && read(master,&value,1)==1 && value==19 &&
           !tcflow(slave,TCION) && read(master,&value,1)==1 && value==17;''')
    yield 'tcflush', 'discard unread bytes and preserve later data', pair('''
        struct termios t; char ch=0;
        if (!tcgetattr(slave,&t)) {
            cfmakeraw(&t);
            int duplicate=dup(slave);
            ok=duplicate>=0 && !tcsetattr(slave,TCSANOW,&t) && write(master,"xyz",3)==3 &&
               read(slave,&ch,1)==1 && ch=='x' && !tcflush(duplicate,TCIFLUSH) &&
               !fcntl(slave,F_SETFL,O_NONBLOCK) && (fcntl(duplicate,F_GETFL)&O_NONBLOCK);
            errno=0;
            ok=ok && read(duplicate,&ch,1)==-1 && errno==EAGAIN && !fcntl(slave,F_SETFL,0) &&
               write(master,"q",1)==1 && read(slave,&ch,1)==1 && ch=='q';
            if (duplicate>=0) close(duplicate);
        }''')
    for action in ('TCIFLUSH', 'TCOFLUSH', 'TCIOFLUSH'):
        yield 'tcflush', action, pair(f'errno=EDOM; ok=!tcflush(slave,{action}) && errno==EDOM;')
    for name, arg in (('tcflow', 4), ('tcflush', 3)):
        yield name, 'invalid action', pair(f'errno=0; ok={name}(slave,{arg})==-1 && errno==EINVAL;')
    for name, arg in [('tcflow', ',TCOON'), ('tcflush', ',TCIFLUSH'), ('tcdrain', ''), ('tcsendbreak', ',0'),
                      ('tcgetattr', ',&t'), ('tcsetattr', ',TCSANOW,&t'), ('tcgetwinsize', ',&w'),
                      ('tcsetwinsize', ',&w'), ('tcgetpgrp', ''), ('tcgetsid', '')]:
        prefix = 'struct termios t={0}; ' if '&t' in arg else 'struct winsize w={0}; ' if '&w' in arg else ''
        yield name, 'bad descriptor', prefix + f'errno=0; ok={name}(-1{arg})==-1 && errno==EBADF;'
