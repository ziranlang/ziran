"""Scheduling queries for the current thread and invalid task identifiers."""


def declarations():
    yield '#include <sched.h>'
    yield '#include <threads.h>'
    yield '''static int affinity_check(int pid, size_t n, int error) {
      cpu_set_t mask[3], expected[3];
      memset(mask,0xa5,sizeof mask);
      memset(expected,0xa5,sizeof expected);
      errno=57;
      int rc=sched_getaffinity(pid,n,mask);
      if (error) return rc==-1 && errno==error && !memcmp(mask,expected,sizeof mask);
      if (rc || errno!=57 || !CPU_COUNT(mask) || !CPU_ISSET(sched_getcpu(),mask)) return 0;
      memset(expected,0,n);
      if (sched_getaffinity(0,sizeof(cpu_set_t),expected)) return 0;
      return !memcmp(mask,expected,sizeof mask);
    }'''


def checks():
    for pid in ('0', 'gettid()'):
        yield 'sched_getscheduler', pid, f'''
            errno=57; int policy=sched_getscheduler({pid});
            ok=errno==57 && policy>=0 && policy==sched_getscheduler(0) && sched_get_priority_min(policy)>=0;'''
        yield 'sched_getparam', pid, f'''
            struct sched_param p={{-99}}; int policy=sched_getscheduler({pid});
            errno=57; ok=!sched_getparam({pid},&p) && errno==57 && p.sched_priority>=sched_get_priority_min(policy)
                       && p.sched_priority<=sched_get_priority_max(policy);'''
        yield 'sched_rr_get_interval', pid, f'''
            struct timespec t={{-1,-1}}; errno=57;
            ok=!sched_rr_get_interval({pid},&t) && errno==57 && t.tv_sec>=0 && t.tv_nsec>=0 && t.tv_nsec<1000000000;'''
        for n in (1, 2):
            yield 'sched_getaffinity', f'{pid}, {n} sets and guard', f'ok=affinity_check({pid},{n}*sizeof(cpu_set_t),0);'
    for pid, error in [('-1', 'EINVAL'), ('100000000', 'ESRCH')]:
        yield 'sched_getscheduler', pid, f'errno=57; ok=sched_getscheduler({pid})==-1 && errno=={error};'
        yield 'sched_getparam', pid, f'''
            struct sched_param p={{309}}; errno=57;
            ok=sched_getparam({pid},&p)==-1 && errno=={error} && p.sched_priority==309;'''
        yield 'sched_rr_get_interval', pid, f'''
            struct timespec t={{309,111}}; errno=57;
            ok=sched_rr_get_interval({pid},&t)==-1 && errno=={error} && t.tv_sec==309 && t.tv_nsec==111;'''
        yield 'sched_getaffinity', pid, f'ok=affinity_check({pid},sizeof(cpu_set_t),ESRCH);'
    for n in (0, 1):
        yield 'sched_getaffinity', f'short mask {n}', f'ok=affinity_check(0,{n},EINVAL);'
    yield 'sched_getcpu', 'running CPU belongs to allowed set', '''
        cpu_set_t set; errno=57; int cpu=sched_getcpu();
        ok=cpu>=0 && errno==57 && !sched_getaffinity(0,sizeof set,&set) && CPU_ISSET(cpu,&set);'''
    yield 'sched_yield', 'returns success on same thread with same policy', '''
        int tid=gettid(), policy=sched_getscheduler(0); errno=57;
        ok=!sched_yield() && errno==57 && tid==gettid() && policy==sched_getscheduler(0);'''
