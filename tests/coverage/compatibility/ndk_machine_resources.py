"""Resource limits, priority, process and thread CPU usage."""


def declarations():
    yield '#include <sys/resource.h>'
    yield '#include <sys/times.h>'
    yield '''static int check_limit(int key, int wide) {
      struct rlimit a={77,88};
      struct rlimit64 b={77,88};
      errno=57;
      int first=wide ? getrlimit64(key,&b) : getrlimit(key,&a);
      if (key<0 || key>=RLIM_NLIMITS) {
        return first==-1 && errno==EINVAL && a.rlim_cur==77 && a.rlim_max==88 &&
               b.rlim_cur==77 && b.rlim_max==88;
      }
      if (first || errno!=57) return 0;
      if (wide ? getrlimit(key,&a) : getrlimit64(key,&b)) return 0;
      if (b.rlim_cur>b.rlim_max || a.rlim_cur!=(b.rlim_cur>RLIM_INFINITY ? RLIM_INFINITY : (rlim_t)b.rlim_cur)
          || a.rlim_max!=(b.rlim_max>RLIM_INFINITY ? RLIM_INFINITY : (rlim_t)b.rlim_max)) return 0;
      if (key==RLIMIT_NOFILE) return a.rlim_cur>0 && (long)a.rlim_cur==sysconf(_SC_OPEN_MAX);
      if (key==RLIMIT_NPROC && a.rlim_cur!=RLIM_INFINITY) return (long)a.rlim_cur==sysconf(_SC_CHILD_MAX);
      if (key==RLIMIT_STACK) return a.rlim_cur>0;
      return 1;
    }'''
    yield '''static int check_usage(int who) {
      struct rusage u;
      memset(&u,0xa5,sizeof u);
      errno=57;
      if (getrusage(who,&u) || errno!=57) return 0;
      return u.ru_utime.tv_sec>=0 && u.ru_utime.tv_usec>=0 && u.ru_utime.tv_usec<1000000 &&
        u.ru_stime.tv_sec>=0 && u.ru_stime.tv_usec>=0 && u.ru_stime.tv_usec<1000000 &&
        u.ru_maxrss>=0 && !u.ru_ixrss && !u.ru_idrss && !u.ru_isrss && u.ru_minflt>=0 &&
        u.ru_majflt>=0 && !u.ru_nswap && u.ru_inblock>=0 && u.ru_oublock>=0 && !u.ru_msgsnd &&
        !u.ru_msgrcv && !u.ru_nsignals && u.ru_nvcsw>=0 && u.ru_nivcsw>=0;
    }'''


def checks():
    resources = ('CPU FSIZE DATA STACK CORE RSS NPROC NOFILE MEMLOCK AS LOCKS SIGPENDING '
                 'MSGQUEUE NICE RTPRIO RTTIME').split()
    for wide, name in enumerate(('getrlimit', 'getrlimit64')):
        for key in [*('RLIMIT_' + resource for resource in resources), '-1', 'RLIM_NLIMITS']:
            yield name, key, f'ok=check_limit({key},{wide});'
    for key in ('PRIO_PROCESS', 'PRIO_PGRP', 'PRIO_USER'):
        yield 'getpriority', key, f'''
            errno=0; int p=getpriority({key},0);
            ok=errno==0 && p>=-20 && p<=19 && p<=getpriority(PRIO_PROCESS,0) && !errno;'''
    yield 'getpriority', 'explicit calling thread', '''
        errno=0; int p=getpriority(PRIO_PROCESS,gettid());
        ok=!errno && p==getpriority(PRIO_PROCESS,0) && !errno;'''
    for key, who, error in [('-1', 0, 'EINVAL'), ('3', 0, 'EINVAL'), ('PRIO_PROCESS', 100000000, 'ESRCH')]:
        yield 'getpriority', f'{key}, {who}', f'errno=0; ok=getpriority({key},{who})==-1 && errno=={error};'
    for who in ('RUSAGE_SELF', 'RUSAGE_CHILDREN', 'RUSAGE_THREAD'):
        yield 'getrusage', who, f'ok=check_usage({who});'
    for who in (-2, 2):
        yield 'getrusage', f'invalid selector {who}', f'''
            struct rusage u, old;
            memset(&u,0xa5,sizeof u); memset(&old,0xa5,sizeof old); errno=57;
            ok=getrusage({who},&u)==-1 && errno==EINVAL && !memcmp(&u,&old,sizeof u);'''
    yield 'times', 'elapsed, self and child counters advance monotonically', '''
        struct tms a,b;
        memset(&a,0xff,sizeof a); memset(&b,0xff,sizeof b); errno=57;
        clock_t t=times(&a); clock_t u=times(&b);
        ok=errno==57 && t!=(clock_t)-1 && u>=t && a.tms_utime>=0 && a.tms_stime>=0 &&
           a.tms_cutime>=0 && a.tms_cstime>=0 && b.tms_utime>=a.tms_utime && b.tms_stime>=a.tms_stime &&
           b.tms_cutime>=a.tms_cutime && b.tms_cstime>=a.tms_cstime;'''
