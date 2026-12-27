"""Test Bionic's caller-owned thread, lock and process attribute objects."""

# Each row pairs a getter and setter. Start with the default, check changes and
# rejected writes, and verify that a second object retains its initial value.
FIELDS = {
    'pthread_attr': {
        'detachstate': ('PTHREAD_CREATE_JOINABLE', 'PTHREAD_CREATE_DETACHED', '2'),
        'inheritsched': ('PTHREAD_INHERIT_SCHED', 'PTHREAD_EXPLICIT_SCHED', '-1'),
        'schedpolicy': ('SCHED_OTHER', 'SCHED_RR', None),
        'scope': ('PTHREAD_SCOPE_SYSTEM', 'PTHREAD_SCOPE_SYSTEM', '2'),
        'guardsize': (None, '7', None),
        'stacksize': (None, 'PTHREAD_STACK_MIN + 1', 'PTHREAD_STACK_MIN - 1'),
    },
    'pthread_mutexattr': {
        'pshared': ('PTHREAD_PROCESS_PRIVATE', 'PTHREAD_PROCESS_SHARED', '2'),
        'type': ('PTHREAD_MUTEX_DEFAULT', 'PTHREAD_MUTEX_RECURSIVE', '3'),
        'protocol': ('PTHREAD_PRIO_NONE', 'PTHREAD_PRIO_INHERIT', '-1'),
    },
    'pthread_condattr': {
        'pshared': ('PTHREAD_PROCESS_PRIVATE', 'PTHREAD_PROCESS_SHARED', '-1'),
        'clock': ('CLOCK_REALTIME', 'CLOCK_MONOTONIC', '2'),
    },
    'pthread_rwlockattr': {
        'pshared': ('PTHREAD_PROCESS_PRIVATE', 'PTHREAD_PROCESS_SHARED', '2'),
        'kind_np': ('PTHREAD_RWLOCK_PREFER_READER_NP', 'PTHREAD_RWLOCK_PREFER_WRITER_NONRECURSIVE_NP', '2'),
    },
    'pthread_barrierattr': {'pshared': ('PTHREAD_PROCESS_PRIVATE', 'PTHREAD_PROCESS_SHARED', None)},
    'posix_spawnattr': {
        'flags': ('0', 'POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK', '512'),
        'pgroup': ('0', '315', None),
        'schedpolicy': ('SCHED_OTHER', 'SCHED_FIFO', None),
    },
}
TYPES = {'guardsize': 'size_t', 'stacksize': 'size_t', 'clock': 'clockid_t', 'flags': 'short', 'pgroup': 'pid_t'}


def checks():
    for name, fields in FIELDS.items():
        init, destroy = name + '_init', name + '_destroy'
        start = f'{name}_t a, b; if ({init}(&a) || {init}(&b)) return 2; '
        end = f' if ({destroy}(&a) || {destroy}(&b)) return 3;'
        first = next(iter(fields))
        default, change, _ = fields[first]
        for api in (init, destroy):
            yield api, 'initialize, change, destroy and initialize again', f'''
                {name}_t a; {TYPES.get(first, 'int')} value = 99;
                if ({init}(&a)) return 4;
                ok = !{name}_set{first}(&a, {change}) && !{name}_get{first}(&a, &value) && value == ({change});
                if ({destroy}(&a) || {init}(&a)) return 5;
                ok = ok && !{name}_get{first}(&a, &value) && value == ({default}) && !{destroy}(&a);'''
        for field, (default, change, invalid) in fields.items():
            get, put = name + '_get' + field, name + '_set' + field
            initial = f'old == ({default})' if default else (
                'old >= PTHREAD_STACK_MIN' if field == 'stacksize' else 'old >= 4096')
            # Bionic ORs both condition flags into the object. Setting zero
            # succeeds but leaves an enabled bit set until reinitialization.
            restored = change if name == 'pthread_condattr' else 'old'
            body = start + f'''
                {TYPES.get(field, 'int')} old = 99, value = 99;
                ok = !{get}(&a, &old) && {initial} && !{put}(&a, {change}) &&
                     !{get}(&a, &value) && value == ({change}) && !{get}(&b, &value) && value == old &&
                     !{put}(&a, old) && !{get}(&a, &value) && value == ({restored});'''
            for api in (get, put):
                yield api, f'default, {change}, independent object and write initial value', body + end
            if invalid:
                yield put, f'reject {invalid} without changing state', start + f'''
                    {TYPES.get(field, 'int')} value = 99;
                    ok = !{put}(&a, {change}) && {put}(&a, {invalid}) == EINVAL &&
                         !{get}(&a, &value) && value == ({change});''' + end
        if 'schedpolicy' in fields:
            for op in ('get', 'set'):
                yield name + '_' + op + 'schedparam', 'copy priority independently of policy', start + f'''
                    struct sched_param input, output; int policy = -1;
                    input.sched_priority = 11; output.sched_priority = -1;
                    ok = !{name}_getschedparam(&a, &output) && output.sched_priority == 0 &&
                         !{name}_setschedpolicy(&a, SCHED_RR) && !{name}_setschedparam(&a, &input);
                    input.sched_priority = 12;
                    ok = ok && !{name}_getschedparam(&a, &output) && output.sched_priority == 11 &&
                         !{name}_getschedpolicy(&a, &policy) && policy == SCHED_RR &&
                         !{name}_getschedparam(&b, &output) && output.sched_priority == 0;''' + end
    yield 'pthread_attr_setscope', 'process scope unsupported', '''
        pthread_attr_t a; int scope = -1;
        ok = !pthread_attr_init(&a) && pthread_attr_setscope(&a, PTHREAD_SCOPE_PROCESS) == ENOTSUP &&
             !pthread_attr_getscope(&a, &scope) && scope == PTHREAD_SCOPE_SYSTEM && !pthread_attr_destroy(&a);'''
    yield 'pthread_barrierattr_setpshared', 'value other than shared resets to private', '''
        pthread_barrierattr_t a; int shared = -1;
        ok = !pthread_barrierattr_init(&a) && !pthread_barrierattr_setpshared(&a, PTHREAD_PROCESS_SHARED) &&
             !pthread_barrierattr_setpshared(&a, 2) && !pthread_barrierattr_getpshared(&a, &shared) &&
             shared == PTHREAD_PROCESS_PRIVATE && !pthread_barrierattr_destroy(&a);'''
    yield 'pthread_mutexattr_settype', 'preserve shared and protocol settings', '''
        pthread_mutexattr_t a; int shared = -1, type = -1, protocol = -1;
        ok = !pthread_mutexattr_init(&a) && !pthread_mutexattr_setpshared(&a, PTHREAD_PROCESS_SHARED) &&
             !pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT) &&
             !pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK) &&
             !pthread_mutexattr_getpshared(&a, &shared) && shared == PTHREAD_PROCESS_SHARED &&
             !pthread_mutexattr_getprotocol(&a, &protocol) && protocol == PTHREAD_PRIO_INHERIT &&
             !pthread_mutexattr_gettype(&a, &type) && type == PTHREAD_MUTEX_ERRORCHECK &&
             !pthread_mutexattr_destroy(&a);'''
    for api in ('pthread_attr_getstack', 'pthread_attr_setstack'):
        yield api, 'aligned region, reject misaligned address and length', '''
            pthread_attr_t a; size_t n = 0, size = 0; void *result = NULL;
            char *region = malloc(131072); if (!region) return 6;
            char *base = region + ((65536 - ((uintptr_t)region % 65536)) % 65536);
            ok = !pthread_attr_init(&a) && !pthread_attr_getstack(&a, &result, &n) && !result &&
                 !pthread_attr_getstacksize(&a, &size) && n == size && size >= PTHREAD_STACK_MIN &&
                 !pthread_attr_setstack(&a, base, 65536) && pthread_attr_setstack(&a, base + 1, 32768) == EINVAL &&
                 pthread_attr_setstack(&a, base, 32769) == EINVAL && !pthread_attr_getstack(&a, &result, &n) &&
                 result == base && n == 65536 && !pthread_attr_getstacksize(&a, &size) && size == n &&
                 !pthread_attr_destroy(&a); free(region);'''
    for field, other in [('sigmask', 'sigdefault'), ('sigdefault', 'sigmask')]:
        for suffix in ('', '64'):
            for op in ('get', 'set'):
                yield 'posix_spawnattr_' + op + field + suffix, 'copy first and last signal, isolate sets', f'''
                    posix_spawnattr_t a; sigset{suffix}_t input, output; int last = sizeof(input) * 8;
                    if (posix_spawnattr_init(&a)) return 7;
                    ok = !sigemptyset{suffix}(&input) && !sigaddset{suffix}(&input, 1) &&
                         !sigaddset{suffix}(&input, last) && !posix_spawnattr_set{field}{suffix}(&a, &input) &&
                         !sigemptyset{suffix}(&input) && !posix_spawnattr_get{field}{suffix}(&a, &output);
                    for (int i = 1; i <= last; i++) {{
                      if (sigismember{suffix}(&output, i) != (i == 1 || i == last)) ok = 0;
                    }}
                    ok = ok && !posix_spawnattr_get{other}{suffix}(&a, &output) &&
                         !sigismember{suffix}(&output, 1) && !sigismember{suffix}(&output, last) &&
                         !posix_spawnattr_destroy(&a);'''
