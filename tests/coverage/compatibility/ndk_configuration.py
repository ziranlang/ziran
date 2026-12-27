"""Bionic feature levels and live limits. An unsupported option can preserve errno."""


# Compare against the pinned libc, including ABI-specific answers. The two
# spellings of IOV_MAX use the same selector. Neither earns a separate export.
FIXED = {
    '1': 'SAVED_IDS XOPEN_ENH_I18N XOPEN_SHM XOPEN_REALTIME XOPEN_REALTIME_THREADS XOPEN_UNIX AIO_MAX REGEXP SHELL',
    '2': 'COLL_WEIGHTS_MAX AIO_LISTIO_MAX',
    '4': 'THREAD_DESTRUCTOR_ITERATIONS',
    '6': 'TZNAME_MAX',
    '8': 'MQ_OPEN_MAX SYMLOOP_MAX',
    '20': 'STREAM_MAX',
    '32': 'EXPR_NEST_MAX DELAYTIMER_MAX MQ_PRIO_MAX RTSIG_MAX SIGQUEUE_MAX TIMER_MAX TTY_NAME_MAX',
    '65': 'NSIG',
    '99': 'BC_BASE_MAX BC_SCALE_MAX',
    '128': 'PASS_MAX THREAD_KEYS_MAX',
    '255': 'RE_DUP_MAX HOST_NAME_MAX',
    '256': 'SEM_NSEMS_MAX LOGIN_NAME_MAX',
    '700': 'XOPEN_VERSION',
    '1000': 'BC_STRING_MAX',
    '1024': 'IOV_MAX UIO_MAXIOV GETGR_R_SIZE_MAX GETPW_R_SIZE_MAX',
    '2048': 'BC_DIM_MAX LINE_MAX',
    '65536': 'NGROUPS_MAX',
    '1073741823': 'SEM_VALUE_MAX',
    '0': 'AIO_PRIO_DELTA_MAX',
    'LONG_MAX': 'ATEXIT_MAX',
    'PTHREAD_STACK_MIN': 'THREAD_STACK_MIN',
    '(sizeof(long)==4 ? 1 : -1)': 'V7_ILP32_OFF32',
    '(sizeof(long)==8 ? 1 : -1)': 'V7_LP64_OFF64 V7_LPBIG_OFFBIG',
    '200809': '''2_C_BIND 2_CHAR_TERM 2_VERSION JOB_CONTROL VERSION FSYNC MAPPED_FILES MEMLOCK MEMLOCK_RANGE
                 MEMORY_PROTECTION PRIORITY_SCHEDULING REALTIME_SIGNALS SEMAPHORES SYNCHRONIZED_IO TIMERS THREADS
                 THREAD_ATTR_STACKADDR THREAD_ATTR_STACKSIZE THREAD_PRIORITY_SCHEDULING THREAD_SAFE_FUNCTIONS
                 MONOTONIC_CLOCK ADVISORY_INFO BARRIERS CLOCK_SELECTION CPUTIME IPV6 RAW_SOCKETS READER_WRITER_LOCKS
                 SPAWN SPIN_LOCKS THREAD_CPUTIME THREAD_PROCESS_SHARED TIMEOUTS''',
    '-1': '''2_C_DEV 2_FORT_DEV 2_FORT_RUN 2_LOCALEDEF 2_SW_DEV 2_UPE XOPEN_CRYPT XOPEN_LEGACY ASYNCHRONOUS_IO
             MESSAGE_PASSING PRIORITIZED_IO SHARED_MEMORY_OBJECTS THREAD_THREADS_MAX THREAD_PRIO_INHERIT
             THREAD_PRIO_PROTECT 2_PBS 2_PBS_ACCOUNTING 2_PBS_CHECKPOINT 2_PBS_LOCATE 2_PBS_MESSAGE 2_PBS_TRACK
             SPORADIC_SERVER SS_REPL_MAX THREAD_ROBUST_PRIO_INHERIT THREAD_ROBUST_PRIO_PROTECT THREAD_SPORADIC_SERVER
             TRACE TRACE_EVENT_FILTER TRACE_EVENT_NAME_MAX TRACE_INHERIT TRACE_LOG TRACE_NAME_MAX TRACE_SYS_MAX
             TRACE_USER_EVENT_MAX TYPED_MEMORY_OBJECTS V7_ILP32_OFFBIG XOPEN_STREAMS XOPEN_UUCP''',
}


def declarations():
    yield '#include <limits.h>'
    yield '#include <pthread.h>'
    yield '#include <sys/resource.h>'
    # Only Bionic sees the kernel's sysfs via libc. ZX uses an isolated file
    # namespace, so a libc opendir there cannot validate the host directory.
    yield """#ifdef __BIONIC__
    #include <dirent.h>
    #endif
    static int cache_discovery_error(void) {
    #ifdef __BIONIC__
      DIR *dir=opendir("/sys/devices/system/cpu/cpu0/cache");
      if (!dir) return errno;
      closedir(dir);
    #endif
      return 57;
    }"""
    yield '''static long argument_limit(void) {
      struct rlimit64 r;
      if (getrlimit64(RLIMIT_STACK,&r)) return -1;
      unsigned long long n=r.rlim_cur/4;
      return n<131072 ? 131072 : n>6291456 ? 6291456 : (long)n;
    }'''


def checks():
    for expected, names in FIXED.items():
        for key in names.split():
            yield 'sysconf', key, f'errno=57; ok=sysconf(_SC_{key})=={expected} && errno==57;'
    for key in ('2_C_VERSION', 'XOPEN_XCU_VERSION', 'XBS5_ILP32_OFF32', 'XBS5_ILP32_OFFBIG',
                'XBS5_LP64_OFF64', 'XBS5_LPBIG_OFFBIG'):
        yield 'sysconf', key, f'errno=57; ok=sysconf(_SC_{key})==-1 && errno==EINVAL;'
    for number in (-1, 86, 95, 159, 9999):
        yield 'sysconf', f'unknown {number}', f'errno=57; ok=sysconf({number})==-1 && errno==EINVAL;'
    for key, expected in [('PAGESIZE', 'getpagesize()'), ('PAGE_SIZE', 'getpagesize()'), ('CLK_TCK', '100'),
                          ('NPROCESSORS_CONF', 'get_nprocs_conf()'), ('NPROCESSORS_ONLN', 'get_nprocs()'),
                          ('PHYS_PAGES', 'get_phys_pages()'), ('ARG_MAX', 'argument_limit()')]:
        yield 'sysconf', key, f'errno=57; long v=sysconf(_SC_{key}); ok=errno==57 && v>0 && v=={expected};'
    yield 'sysconf', 'AVPHYS_PAGES', '''
        errno=57; long n=sysconf(_SC_AVPHYS_PAGES);
        ok=errno==57 && n>=0 && n<=get_phys_pages();'''
    for key, limit in [('CHILD_MAX', 'NPROC'), ('OPEN_MAX', 'NOFILE')]:
        yield 'sysconf', key, f'''
            struct rlimit r;
            errno=57; long n=sysconf(_SC_{key});
            ok=errno==57 && !getrlimit(RLIMIT_{limit},&r) && n==(long)r.rlim_cur;'''
    for level in ('1_ICACHE', '1_DCACHE', '2_CACHE', '3_CACHE', '4_CACHE'):
        for prop in ('SIZE', 'ASSOC', 'LINESIZE'):
            key = f'LEVEL{level}_{prop}'
            expected = 'cache_discovery_error()' if key == 'LEVEL1_ICACHE_SIZE' else '57'
            yield 'sysconf', key, f'''
                int expected={expected};
                errno=57; long n=sysconf(_SC_{key}); int first=errno;
                errno=58; long again=sysconf(_SC_{key});
                ok=first==expected && (expected==57 || n==0) && n>=0 && n==again && errno==58;'''
