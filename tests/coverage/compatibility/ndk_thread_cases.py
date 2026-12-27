"""Thread identity, local storage, one-time initialization and C11 synchronization."""


def declarations():
    yield '#include <threads.h>'
    yield '#include <unistd.h>'
    yield '''static int initialized, destroyed;
        static void initialize(void) { initialized++; }
        static void destroy_value(void *p) { if(p) destroyed++; }'''


def checks():
    for name in ('pthread_self', 'pthread_equal', 'pthread_gettid_np'):
        yield name, 'same caller and kernel thread ID', '''
            pthread_t caller=pthread_self();
            ok=pthread_equal(caller,pthread_self()) && pthread_gettid_np(caller)==gettid();'''
    yield 'pthread_getcpuclockid', 'same time domain as current thread CPU clock', '''
        clockid_t id; struct timespec a,b,c;
        if(pthread_getcpuclockid(pthread_self(),&id) || clock_gettime(CLOCK_THREAD_CPUTIME_ID,&a) ||
           clock_gettime(id,&b) || clock_gettime(CLOCK_THREAD_CPUTIME_ID,&c)) return 30;
        ok=(b.tv_sec>a.tv_sec || (b.tv_sec==a.tv_sec && b.tv_nsec>=a.tv_nsec)) &&
           (b.tv_sec<c.tv_sec || (b.tv_sec==c.tv_sec && b.tv_nsec<=c.tv_nsec));'''
    for name in ('thrd_current', 'thrd_equal'):
        yield name, 'C11 and POSIX identify the same calling thread', '''
            thrd_t t=thrd_current();
            ok=thrd_equal(t,thrd_current()) && pthread_equal(t,pthread_self()) && pthread_gettid_np(t)==gettid();'''
    yield 'thrd_sleep', 'positive relative wait', '''
        struct timespec ts, delay={0,1000000}; deadline(CLOCK_MONOTONIC,&ts);
        ok=!thrd_sleep(&delay,NULL) && reached(CLOCK_MONOTONIC,&ts);'''
    yield 'thrd_sleep', 'negative duration', '''
        struct timespec delay={0,-1}; ok=thrd_sleep(&delay,NULL)<-1;'''
    for name, typ, initial in [('pthread_once', 'pthread_once_t', 'PTHREAD_ONCE_INIT'),
                                ('call_once', 'once_flag', 'ONCE_FLAG_INIT')]:
        yield name, 'each independent control initializes exactly once', f'''
            {typ} a={initial}, b={initial}; initialized=0;
            {name}(&a,initialize); {name}(&a,initialize); ok=initialized==1;
            {name}(&b,initialize); {name}(&a,initialize); ok=ok && initialized==2;'''
    for name in ('pthread_key_create', 'pthread_setspecific', 'pthread_getspecific', 'pthread_key_delete'):
        yield name, 'independent bindings and deletion without destructor', '''
            pthread_key_t a,b; int x=5,y=19; destroyed=0;
            if(pthread_key_create(&a,destroy_value) || pthread_key_create(&b,NULL)) return 31;
            ok=a!=b && !pthread_getspecific(a) && !pthread_getspecific(b) && !pthread_setspecific(a,&x) &&
               !pthread_setspecific(b,&y) && pthread_getspecific(a)==&x && pthread_getspecific(b)==&y &&
               !pthread_setspecific(b,NULL) && !pthread_getspecific(b) && !pthread_key_delete(a) &&
               !destroyed && !pthread_key_delete(b);'''
    yield 'pthread_key_create', 'no value survives deletion and reallocation', '''
        int value=7; ok=1;
        for(int i=0;i<256;i++) {
            pthread_key_t a;
            if(pthread_key_create(&a,NULL) || pthread_getspecific(a) || pthread_setspecific(a,&value) ||
               pthread_getspecific(a)!=&value || pthread_key_delete(a)) { ok=0; break; }
        }'''
    for name in ('tss_create', 'tss_set', 'tss_get', 'tss_delete'):
        yield name, 'C11 and pthread keys share values, deletion skips destructors', '''
            tss_t a; int x=2,y=17; destroyed=0;
            if(tss_create(&a,destroy_value)!=thrd_success) return 32;
            ok=!tss_get(a) && tss_set(a,&x)==thrd_success && pthread_getspecific(a)==&x &&
               !pthread_setspecific(a,&y) && tss_get(a)==&y;
            tss_delete(a); ok=ok && !destroyed;'''
    for name in ('mtx_init', 'mtx_lock', 'mtx_unlock', 'mtx_trylock', 'mtx_destroy'):
        yield name, 'recursive ownership survives nested try and release', '''
            mtx_t m; if(mtx_init(&m,mtx_plain|mtx_recursive)!=thrd_success) return 33;
            ok=mtx_lock(&m)==thrd_success && mtx_trylock(&m)==thrd_success &&
               mtx_unlock(&m)==thrd_success && mtx_unlock(&m)==thrd_success;
            mtx_destroy(&m);'''
    for mode in ('0', 'mtx_recursive', 'mtx_timed|mtx_plain', 'mtx_timed|mtx_plain|mtx_recursive', '8'):
        yield 'mtx_init', 'invalid mode ' + mode, f'mtx_t m; ok=mtx_init(&m,{mode})==thrd_error;'
    yield 'mtx_trylock', 'plain mutex is busy', '''
        mtx_t m; if(mtx_init(&m,mtx_plain)!=thrd_success) return 34;
        ok=mtx_lock(&m)==thrd_success && mtx_trylock(&m)==thrd_busy &&
           mtx_unlock(&m)==thrd_success && mtx_trylock(&m)==thrd_success && mtx_unlock(&m)==thrd_success;
        mtx_destroy(&m);'''
    yield 'mtx_timedlock', 'immediate success then absolute deadline', '''
        mtx_t m; struct timespec ts={0,0};
        if(mtx_init(&m,mtx_timed)!=thrd_success || mtx_timedlock(&m,&ts)!=thrd_success) return 35;
        deadline(CLOCK_REALTIME,&ts);
        ok=mtx_timedlock(&m,&ts)==thrd_timedout && reached(CLOCK_REALTIME,&ts) && mtx_unlock(&m)==thrd_success;
        mtx_destroy(&m);'''
    for name in ('cnd_init', 'cnd_signal', 'cnd_broadcast', 'cnd_timedwait', 'cnd_destroy'):
        yield name, 'unobserved signals do not prevent timeout or reacquisition', '''
            mtx_t m; cnd_t c; struct timespec ts={0,0};
            if(mtx_init(&m,mtx_plain)!=thrd_success || cnd_init(&c)!=thrd_success) return 36;
            ok=cnd_signal(&c)==thrd_success && cnd_broadcast(&c)==thrd_success && mtx_lock(&m)==thrd_success &&
               cnd_timedwait(&c,&m,&ts)==thrd_timedout && mtx_trylock(&m)==thrd_busy && mtx_unlock(&m)==thrd_success;
            cnd_destroy(&c); mtx_destroy(&m);'''
