"""File description locks and process-owned byte ranges."""


def declarations():
    yield '#include <sys/file.h>'


def checks():
    start = '''int fd=open("locked",O_CREAT|O_EXCL|O_RDWR,0600), second=open("locked",O_RDWR),
        other=open("locked",O_RDONLY), copy=dup(fd);
        if(fd<0 || second<0 || other<0 || copy<0 || unlink("locked")) return 20;
        errno=0;'''
    finish = '''if(close(fd) || close(copy) || close(other) || close(second)) return 21;'''
    yield 'flock', 'shared locks coexist and block exclusive acquisition', start + '''
        ok=!flock(fd,LOCK_SH) && !flock(other,LOCK_SH) && flock(second,LOCK_EX|LOCK_NB)==-1 &&
           errno==EWOULDBLOCK && !flock(fd,LOCK_UN) && flock(second,LOCK_EX|LOCK_NB)==-1 &&
           errno==EWOULDBLOCK && !flock(other,LOCK_UN) && !flock(second,LOCK_EX|LOCK_NB);''' + finish
    yield 'flock', 'duplicate unlocks original and supports conversion', start + '''
        ok=!flock(fd,LOCK_EX) && !flock(copy,LOCK_EX|LOCK_NB) && flock(other,LOCK_SH|LOCK_NB)==-1 &&
           errno==EWOULDBLOCK && !flock(copy,LOCK_SH) && !flock(other,LOCK_SH|LOCK_NB) &&
           !flock(other,LOCK_UN) && !flock(copy,LOCK_UN) && !flock(second,LOCK_EX|LOCK_NB);''' + finish
    yield 'flock', 'lock survives until last duplicate closes', start + '''
        ok=!flock(copy,LOCK_EX) && !close(fd) && flock(other,LOCK_EX|LOCK_NB)==-1 &&
           errno==EWOULDBLOCK && !close(copy) && !flock(other,LOCK_EX|LOCK_NB) && !close(other) && !close(second);'''
    yield 'flock', 'failed shared upgrade gives up earlier lock', start + '''
        ok=!flock(fd,LOCK_SH) && !flock(other,LOCK_SH) && flock(copy,LOCK_EX|LOCK_NB)==-1 &&
           errno==EWOULDBLOCK && !flock(other,LOCK_EX|LOCK_NB);''' + finish
    for cmd in ('0','LOCK_NB','LOCK_EX|LOCK_SH','64'):
        yield 'flock', 'invalid operation '+cmd, start+f'ok=flock(fd,{cmd})==-1 && errno==EINVAL;'+finish
    yield 'flock', 'invalid descriptor', 'errno=0;ok=flock(-1,LOCK_EX)==-1 && errno==EBADF;'
    for name in ('lockf', 'lockf64'):
        for size in ('0','6','-4'):
            yield name, 'same-process range '+size, start+f'''
                ok=lseek(fd,5,SEEK_SET)==5 && !{name}(fd,F_LOCK,{size}) && !{name}(second,F_TEST,0) &&
                   !{name}(copy,F_TLOCK,{size}) && !{name}(fd,F_ULOCK,{size}) && lseek(fd,0,SEEK_CUR)==5;
                '''+finish
        for label, args, error in [('bad fd','-1,F_LOCK,0','EBADF'),('unknown command','fd,99,0','EINVAL'),
                                   ('read-only descriptor','other,F_TLOCK,3','EBADF'),
                                   ('before start','fd,F_TLOCK,-1','EINVAL')]:
            yield name,label,start+f'ok={name}({args})==-1 && errno=={error};'+finish
        yield name, 'unlock the middle of a range, reacquire across both ends', start + f'''
            ok=!{name}(fd,F_TLOCK,32) && lseek(fd,8,SEEK_SET)==8 && !{name}(copy,F_ULOCK,16) &&
                !{name}(second,F_TEST,32) && !{name}(second,F_LOCK,32) && !{name}(fd,F_ULOCK,0);''' + finish
        yield name, 'read-only test and unlock', start + f'''
            ok=!{name}(fd,F_TLOCK,0) && !{name}(other,F_TEST,3) && !{name}(other,F_ULOCK,0);''' + finish
