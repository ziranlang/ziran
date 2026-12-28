"""Direct Bionic kernel timer IDs, independent of libc's pointer handles."""

import re

import ndk_clock_timers


def direct(code):
    # Use exactly the public suite's five clock domains, bounds and error
    # postconditions. A valid kernel ID can be zero, so use -1 as the guard.
    code = code.replace('timer_t timer=NULL', 'int timer=-1').replace('timer==NULL', 'timer==-1')
    code = re.sub(r'\btimer_t\b', 'int', code)
    return re.sub(r'\btimer_(create|delete|gettime|settime|getoverrun)\(', r'__timer_\1(', code)


def declarations():
    yield '#include <time.h>'
    yield '#include <signal.h>'
    yield '''#ifdef __ANDROID__
    int __timer_create(clockid_t, struct sigevent *, int *);
    int __timer_delete(int);
    int __timer_getoverrun(int);
    int __timer_gettime(int, struct itimerspec *);
    int __timer_settime(int, int, const struct itimerspec *, struct itimerspec *);
    #endif'''
    for code in ndk_clock_timers.declarations():
        if not code.startswith('#include'):
            yield direct(code)


def checks():
    for name, label, code in ndk_clock_timers.checks():
        yield '__' + name, label, direct(code)
    for name, args in [('__timer_delete', ''), ('__timer_getoverrun', ''),
                       ('__timer_gettime', ',&out'), ('__timer_settime', ',0,&value,&out')]:
        for stale in (False, True):
            setup = 'if (!make_timer(CLOCK_MONOTONIC,&id) || __timer_delete(id)) return 82;' if stale else ''
            yield name, 'deleted ID' if stale else 'negative ID', f'''
                int id=-1;
                struct itimerspec value={{{{0,0}},{{600,0}}}}, out={{{{1,2}},{{3,4}}}};
                {setup}
                errno=57;
                ok={name}(id{args})==-1 && errno==EINVAL && out.it_interval.tv_sec==1 &&
                   out.it_interval.tv_nsec==2 && out.it_value.tv_sec==3 && out.it_value.tv_nsec==4;'''
    yield '__timer_create', 'integer ID and adjacent guards', '''
        int ids[3]={-901,-1,902};
        if (make_timer(CLOCK_MONOTONIC,&ids[1])) {
          ok=ids[0]==-901 && ids[1]>=0 && ids[2]==902;
          if (__timer_delete(ids[1])) ok=0;
        }'''
    for name, args, error in [('__timer_gettime', ',NULL', 'EFAULT'),
                              ('__timer_settime', ',0,NULL,NULL', 'EINVAL')]:
        yield name, 'null timespec leaves timer usable', f'''
            int id;
            if (make_timer(CLOCK_MONOTONIC,&id)) {{
              struct itimerspec now;
              errno=57;
              ok={name}(id{args})==-1 && errno=={error} && !__timer_gettime(id,&now) && zero_timer(&now);
              if (__timer_delete(id)) ok=0;
            }}'''
