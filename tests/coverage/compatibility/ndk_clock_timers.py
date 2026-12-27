"""POSIX clock timers with SIGEV_NONE. No signals or worker threads are sent."""


CLOCKS = ('REALTIME', 'MONOTONIC', 'BOOTTIME', 'PROCESS_CPUTIME_ID', 'THREAD_CPUTIME_ID')


def declarations():
    yield '#include <time.h>'
    yield '#include <signal.h>'
    yield '''static int make_timer(clockid_t clock, timer_t *out) {
      struct sigevent event;
      memset(&event,0,sizeof event);
      event.sigev_notify=SIGEV_NONE;
      errno=57;
      return timer_create(clock,&event,out)==0 && errno==57;
    }
    static int zero_timer(const struct itimerspec *value) {
      return !value->it_interval.tv_sec && !value->it_interval.tv_nsec &&
             !value->it_value.tv_sec && !value->it_value.tv_nsec;
    }
    static int running_timer(const struct itimerspec *value, long seconds, long interval) {
      return value->it_value.tv_sec>=seconds-30 && value->it_value.tv_sec<=seconds &&
             value->it_value.tv_nsec>=0 && value->it_value.tv_nsec<1000000000 &&
             value->it_interval.tv_sec==interval && value->it_interval.tv_nsec==11;
    }
    static int clock_timer_check(clockid_t clock, int mode) {
      timer_t timer;
      if (!make_timer(clock,&timer)) return 0;
      struct itimerspec value={{3,11},{600,0}}, old={{7,8},{9,10}}, now={{9,10},{11,12}};
      int pass=!timer_gettime(timer,&now) && errno==57 && zero_timer(&now);
      if (mode && pass) {
        pass=!timer_settime(timer,0,&value,&old) && errno==57 && zero_timer(&old) &&
             !timer_gettime(timer,&now) && errno==57 && running_timer(&now,600,3);
        if (mode==2) {
          value.it_value.tv_sec=900;
          value.it_interval.tv_sec=7;
          pass=pass && !timer_settime(timer,0,&value,&old) && errno==57 &&
               running_timer(&old,600,3) && !timer_gettime(timer,&now) &&
               errno==57 && running_timer(&now,900,7);
        } else if (mode==3) {
          pass=pass && timer_getoverrun(timer)==0 && errno==57;
        } else if (mode==4) {
          timer_t other;
          if (make_timer(clock,&other)) {
            pass=pass && other!=timer && !timer_gettime(other,&now) && zero_timer(&now);
            int removed=timer_delete(other);
            pass=pass && !removed && errno==57 && !timer_gettime(timer,&now) &&
                 running_timer(&now,600,3);
          } else pass=0;
        }
      }
      errno=58;
      return !timer_delete(timer) && errno==58 && pass;
    }'''


def checks():
    for name in CLOCKS:
        for mode, (symbol, label) in enumerate([
            ('timer_create', 'initially disarmed'), ('timer_gettime', 'armed countdown and interval'),
            ('timer_settime', 'replace and read previous deadline'),
            ('timer_getoverrun', 'no notification pending'),
            ('timer_delete', 'delete a peer without disturbing the armed timer'),
        ]):
            yield symbol, f'{name} {label}', f'ok=clock_timer_check(CLOCK_{name},{mode});'
    for clock, error in [('CLOCK_MONOTONIC_RAW', 'ENOTSUP'), ('CLOCK_MONOTONIC_COARSE', 'ENOTSUP'),
                         ('CLOCK_REALTIME_COARSE', 'ENOTSUP'), ('42', 'EINVAL')]:
        yield 'timer_create', f'unsupported clock {clock} keeps output intact', f'''
            struct sigevent event;
            memset(&event,0,sizeof event); event.sigev_notify=SIGEV_NONE;
            timer_t timer=NULL;
            errno=57; int rc=timer_create({clock},&event,&timer);
            ok=rc==-1 && errno=={error} && timer==NULL;
            if (!rc) timer_delete(timer);'''
    for field in ('it_value', 'it_interval'):
        for part, n in [('tv_sec', -1), ('tv_nsec', -1), ('tv_nsec', 1000000000)]:
            yield 'timer_settime', f'invalid {field}.{part} {n} preserves old output and timer', f'''
                timer_t timer;
                if (make_timer(CLOCK_MONOTONIC,&timer)) {{
                  struct itimerspec value={{{{3,11}},{{600,0}}}}, old={{{{7,8}},{{9,10}}}}, now;
                  int set=timer_settime(timer,0,&value,NULL);
                  value.{field}.{part}={n}; errno=57;
                  ok=!set && timer_settime(timer,0,&value,&old)==-1 && errno==EINVAL &&
                     old.it_interval.tv_sec==7 && old.it_interval.tv_nsec==8 &&
                     old.it_value.tv_sec==9 && old.it_value.tv_nsec==10 &&
                     !timer_gettime(timer,&now) && running_timer(&now,600,3);
                  if (timer_delete(timer)) ok=0;
                }}'''
    for clock in ('MONOTONIC', 'REALTIME', 'BOOTTIME'):
        yield 'timer_gettime', f'{clock} absolute one-shot in the past', f'''
            timer_t timer;
            if (make_timer(CLOCK_{clock},&timer)) {{
              struct itimerspec value={{{{0,0}},{{0,1}}}}, now={{{{3,4}},{{5,6}}}};
              ok=!timer_settime(timer,TIMER_ABSTIME,&value,NULL) && errno==57 &&
                 !timer_gettime(timer,&now) && errno==57 && zero_timer(&now) &&
                 timer_getoverrun(timer)==0 && errno==57;
              if (timer_delete(timer)) ok=0;
            }}'''
