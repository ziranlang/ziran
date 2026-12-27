"""Change limits only on the probe process. Never target another PID for writes."""


def declarations():
    yield '#include <unistd.h>'
    yield '#include <fcntl.h>'
    yield '#include <sys/resource.h>'


def checks():
    for suffix in ('', '64'):
        typ = 'struct rlimit' + suffix
        get, put, exchange = (name + suffix for name in ('getrlimit', 'setrlimit', 'prlimit'))
        start = f'''
            {typ} old,req,actual,prior={{71,73}};
            if({get}(RLIMIT_NOFILE,&old) || old.rlim_cur<32)return 90;
            req=old;errno=71;'''
        for resource in ('CPU FSIZE DATA STACK CORE RSS NPROC NOFILE MEMLOCK AS LOCKS '
                         'SIGPENDING MSGQUEUE NICE RTPRIO RTTIME').split():
            yield exchange, 'read ' + resource + ' by PID and self', f'''
                {typ} expected,a,b;
                if({get}(RLIMIT_{resource},&expected))return 91;
                errno=71;
                ok=!{exchange}(0,RLIMIT_{resource},NULL,&a) &&
                   !{exchange}(getpid(),RLIMIT_{resource},NULL,&b) && errno==71 &&
                   a.rlim_cur==expected.rlim_cur && a.rlim_max==expected.rlim_max &&
                   b.rlim_cur==a.rlim_cur && b.rlim_max==a.rlim_max;'''
        for pid, key, error in [('0', '-1', 'EINVAL'), ('0', 'RLIM_NLIMITS', 'EINVAL'),
                                ('-1', 'RLIMIT_STACK', 'ESRCH'), ('100000000', 'RLIMIT_CPU', 'ESRCH')]:
            yield exchange, f'invalid PID {pid} or resource {key}', start + f'''
                ok={exchange}({pid},{key},NULL,&prior)==-1 && errno=={error} &&
                   prior.rlim_cur==71 && prior.rlim_max==73;'''
        yield exchange, 'read without result buffer', start + f'''
            ok=!{exchange}(0,RLIMIT_NOFILE,NULL,NULL) && errno==71;'''
        for api in (exchange, put):
            call = (f'{exchange}(getpid(),RLIMIT_NOFILE,&req,&prior)' if api == exchange
                    else f'{put}(RLIMIT_NOFILE,&req)')
            saved = ('prior.rlim_cur==old.rlim_cur && prior.rlim_max==old.rlim_max &&'
                     if api == exchange else '')
            yield api, 'soft limit exceeds hard limit', start + f'''
                req.rlim_cur=7;req.rlim_max=6;
                ok={call}==-1 && errno==EINVAL && prior.rlim_cur==71 && prior.rlim_max==73 &&
                   !{get}(RLIMIT_NOFILE,&actual) && actual.rlim_cur==old.rlim_cur && actual.rlim_max==old.rlim_max;'''
            for limit in (0, 3, 5, 10):
                yield api, f'admission, duplicate destination and restoration at {limit}', start + f'''
                    int original=dup(1);
                    int high=fcntl(original,F_DUPFD,21);
                    if(original<0 || high<21)return 92;
                    req.rlim_cur={limit};errno=71;
                    ok=!{call} && errno==71 && {saved}
                       !{get}(RLIMIT_NOFILE,&actual) && actual.rlim_cur=={limit} && actual.rlim_max==old.rlim_max &&
                       sysconf(_SC_OPEN_MAX)=={limit} && fcntl(high,F_GETFD)>=0 && dup2(high,high)==high &&
                       dup2(high,{limit})==-1 && errno==EBADF &&
                       fcntl(original,F_DUPFD,{limit})==-1 && errno==EINVAL;
                    int other=dup(original);
                    if({limit}<=3)ok=ok && other==-1 && errno==EMFILE;
                    else ok=ok && other>=0 && other<{limit} && !close(other);
                    if({put}(RLIMIT_NOFILE,&old) || close(high) || close(original))return 93;
                    ok=ok && sysconf(_SC_OPEN_MAX)==(long)old.rlim_cur;'''
        yield put, 'invalid resource', start + f'''
            ok={put}(RLIM_NLIMITS,&req)==-1 && errno==EINVAL;'''
        yield exchange, 'aliased update and previous value', start + f'''
            req.rlim_cur=15;
            ok=!{exchange}(0,RLIMIT_NOFILE,&req,&req) && errno==71 &&
               req.rlim_cur==old.rlim_cur && req.rlim_max==old.rlim_max &&
               !{get}(RLIMIT_NOFILE,&actual) && actual.rlim_cur==15 && actual.rlim_max==old.rlim_max;
            if({put}(RLIMIT_NOFILE,&old))return 94;'''
        yield put, 'update visible at both widths', start + f'''
            struct rlimit a;struct rlimit64 b;
            req.rlim_cur=29;
            ok=!{put}(RLIMIT_NOFILE,&req) && !getrlimit(RLIMIT_NOFILE,&a) &&
               !getrlimit64(RLIMIT_NOFILE,&b) && a.rlim_cur==29 && b.rlim_cur==29 &&
               a.rlim_max==old.rlim_max && b.rlim_max==old.rlim_max;
            if({put}(RLIMIT_NOFILE,&old))return 95;'''
