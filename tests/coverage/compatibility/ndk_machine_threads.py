"""Calling-thread policy, kernel names and paired cleanup handlers."""


def declarations():
    yield '#include <pthread.h>'
    yield r'''static int thread_name_case(const char *name, size_t size) {
      pthread_t t=pthread_self();
      char before[16],current[16],out[40],expected[40];
      if (pthread_getname_np(t,before,sizeof before)) return 0;
      memset(current,0,sizeof current);
      int error=strlen(name)>15 ? ERANGE : 0;
      if (error) memcpy(current,before,16);
      else memcpy(current,name,strlen(name));
      memset(out,'!',sizeof out); memset(expected,'!',sizeof expected);
      if (size>=16) memcpy(expected,current,16);
      errno=57;
      int set=pthread_setname_np(t,name), saved=errno;
      errno=57;
      int get=pthread_getname_np(t,out,size), after=errno;
      int restored=!pthread_setname_np(t,before);
      char again[16];
      return set==error && saved==57 && get==(size<16 ? ERANGE : 0) && after==57 &&
             !memcmp(out,expected,sizeof out) && restored && !pthread_getname_np(t,again,16) &&
             !memcmp(again,before,16);
    }
    static int called;
    static void record_cleanup(void *arg) { called=called*10+*(int *)arg; }
    static void nested_cleanup(void *arg) {
      int n=9;
      record_cleanup(arg);
      pthread_cleanup_push(record_cleanup,&n);
      pthread_cleanup_pop(1);
    }'''


def checks():
    yield 'pthread_getschedparam', 'self agrees with scheduler policy and priority', '''
        int policy=-1; struct sched_param a={-1},b={-2};
        errno=57; ok=!pthread_getschedparam(pthread_self(),&policy,&a) && errno==57 &&
          policy==sched_getscheduler(0) && !sched_getparam(0,&b) && a.sched_priority==b.sched_priority;'''
    for n in (0, 1, 3, 4, 15, 16, 17, 40):
        yield 'pthread_getname_np', f'{n} bytes, guard and padding', f'ok=thread_name_case("abc",{n});'
    for name in ('', 'x', '123456789012345', '1234567890123456', 'name too long for Linux',
                 r'a b\nc', r'\303\251', r'\377'):
        yield 'pthread_setname_np', f'name <{name}> and restore', f'ok=thread_name_case("{name}",16);'
    yield '__pthread_cleanup_push', 'nested links, arguments and no early execution', '''
        __pthread_cleanup_t a,b;
        int x=1,y=2; called=0; errno=57;
        __pthread_cleanup_push(&a,record_cleanup,&x);
        __pthread_cleanup_push(&b,nested_cleanup,&y);
        ok=errno==57 && !called && b.__cleanup_prev==&a && b.__cleanup_arg==&y &&
           a.__cleanup_arg==&x && a.__cleanup_routine==record_cleanup && b.__cleanup_routine==nested_cleanup;
        __pthread_cleanup_pop(&b,0); __pthread_cleanup_pop(&a,0);
        ok=ok && !called;'''
    for execute, want in [(0, 3), (1, 73), (2, 73), (-1, 73)]:
        yield '__pthread_cleanup_pop', f'execute {execute}, then outer handler', f'''
            int x=3,y=7; called=0; errno=57;
            pthread_cleanup_push(record_cleanup,&x);
            pthread_cleanup_push(record_cleanup,&y);
            pthread_cleanup_pop({execute});
            pthread_cleanup_pop(1);
            ok=called=={want} && errno==57;'''
    yield '__pthread_cleanup_pop', 'handler enters a nested cleanup scope', '''
        int x=3,y=7; called=0;
        pthread_cleanup_push(record_cleanup,&x);
        pthread_cleanup_push(nested_cleanup,&y);
        pthread_cleanup_pop(1);
        pthread_cleanup_pop(1);
        ok=called==793;'''
