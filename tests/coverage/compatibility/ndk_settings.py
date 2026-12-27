"""Exercise descriptor bitsets and in-memory terminal settings without a device."""


def declarations():
    yield '#include <termios.h>'
    yield '#include <sys/select.h>'
    yield '''#ifdef __ANDROID__
extern void __FD_SET_chk(int, fd_set *, size_t);
extern void __FD_CLR_chk(int, fd_set *, size_t);
extern int __FD_ISSET_chk(int, const fd_set *, size_t);
#endif'''


def checks():
    for name in ('__FD_SET_chk', '__FD_CLR_chk', '__FD_ISSET_chk'):
        for index in (0, 31, 63, 64, 1023):
            yield name, f'bit {index} and neighbor', f'''
                fd_set s; FD_ZERO(&s); int a={index}, b=a^1;
                FD_SET(b,&s); ok = !__FD_ISSET_chk(a,&s,sizeof s);
                __FD_SET_chk(a,&s,sizeof s); __FD_SET_chk(a,&s,sizeof s);
                ok = ok && FD_ISSET(a,&s) && __FD_ISSET_chk(a,&s,sizeof s) && FD_ISSET(b,&s);
                __FD_CLR_chk(a,&s,sizeof s); ok = ok && !FD_ISSET(a,&s) && FD_ISSET(b,&s);'''
    for name in ('cfgetispeed', 'cfgetospeed'):
        for rate in ('B0', 'B9600', 'B115200', 'B4000000'):
            yield name, rate, (f'struct termios t = {{0}}; t.c_cflag = {rate} | CS7 | CLOCAL; '
                               f'ok = {name}(&t) == {rate};')
    for name in ('cfsetspeed', 'cfsetispeed', 'cfsetospeed'):
        for rate in ('B0', 'B300', 'B38400', 'B115200', 'B4000000'):
            yield name, rate, (f'struct termios t = {{0}}; t.c_cflag = B9600 | PARENB; '
                               f'ok = {name}(&t,{rate}) == 0 && t.c_cflag == ({rate} | PARENB) && '
                               f'cfgetispeed(&t) == {rate} && cfgetospeed(&t) == {rate};')
        yield name, 'invalid bits leave settings unchanged', (
            'struct termios t = {0}; t.c_cflag = B9600 | PARENB; errno = 0; '
            f'ok = {name}(&t,0x1010) == -1 && errno == EINVAL && t.c_cflag == (B9600 | PARENB);')
    for fill in (0, 255):
        yield 'cfmakeraw', f'fill byte {fill}', f'''
            struct termios t; memset(&t,{fill},sizeof t); cfmakeraw(&t); unsigned v={"~0U" if fill else "0"};
            ok = t.c_iflag==(v & ~0x5ebU) && t.c_oflag==(v & ~1U) && t.c_lflag==(v & ~0x804bU) &&
                 t.c_cflag==((v & ~0x130U) | 0x30U) && t.c_cc[VMIN]==1 && t.c_cc[VTIME]==0 && t.c_cc[0]=={fill};'''
