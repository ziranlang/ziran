"""Use one mapped ID per kind. Never change credentials outside the probe."""

import ndk_mapped_ipc


def declarations():
    yield '#include <sched.h>'
    yield '#include <sys/capability.h>'
    yield '#include <sys/fsuid.h>'
    yield '#include <unistd.h>'
    yield ndk_mapped_ipc.MAP_IDS
    yield '''
    typedef struct __user_cap_data_struct caps_t[_LINUX_CAPABILITY_U32S_3];
    static void read_caps(pid_t pid, caps_t data) {
        struct __user_cap_header_struct header = {_LINUX_CAPABILITY_VERSION_3, pid};
        if (capget(&header, data)) abort();
    }
    static int same_groups(size_t count) {
        int n = getgroups(0, NULL);
        if (n < 0 || n > 65536) abort();
        gid_t *before = calloc(n + 1, sizeof *before), *after = calloc(n + 1, sizeof *after);
        if (!before || !after || getgroups(n, before) != n) abort();
        gid_t own = getgid();
        errno = 0;
        int result = setgroups(count, count ? &own : NULL) == -1 && errno == EPERM &&
                     getgroups(n, after) == n && !memcmp(before, after, n * sizeof *before);
        free(before);
        free(after);
        return result;
    }'''
    for kind in ('uid', 'gid'):
        yield f'''
    static int same_{kind}({kind}_t own) {{
        {kind}_t r, e, s;
        return !getres{kind}(&r, &e, &s) && r == own && e == own && s == own &&
               get{kind}() == own && gete{kind}() == own;
    }}'''


def capabilities():
    yield 'capget', 'PID zero and explicit caller agree on both words', '''
        caps_t a, b;
        memset(a, 0xff, sizeof a);
        memset(b, 0, sizeof b);
        read_caps(0, a);
        read_caps(gettid(), b);
        ok = !memcmp(a, b, sizeof a) && (a[0].effective & (1U << CAP_IPC_OWNER)) &&
             !(a[0].effective & ~a[0].permitted) && !(a[1].effective & ~a[1].permitted);'''
    for name in ('capget', 'capset'):
        yield name, 'reject unknown version, return supported version and preserve capabilities', f'''
            struct __user_cap_header_struct header = {{0, 0}};
            caps_t before, after, empty = {{0}};
            read_caps(0, before);
            errno = 0;
            ok = {name}(&header, empty) == -1 && errno == EINVAL &&
                 header.version == _LINUX_CAPABILITY_VERSION_3;
            read_caps(0, after);
            ok = ok && !memcmp(before, after, sizeof before);'''
    yield 'capset', 'drop one effective bit without changing permitted or inheritable sets', '''
        struct __user_cap_header_struct header = {_LINUX_CAPABILITY_VERSION_3, 0};
        caps_t wanted, after;
        read_caps(0, wanted);
        if (!(wanted[0].effective & (1U << CAP_IPC_OWNER))) abort();
        wanted[0].effective &= ~(1U << CAP_IPC_OWNER);
        ok = !capset(&header, wanted);
        read_caps(gettid(), after);
        ok = ok && !memcmp(wanted, after, sizeof wanted);'''
    yield 'capset', 'clear both capability words before checking ID changes', '''
        struct __user_cap_header_struct header = {_LINUX_CAPABILITY_VERSION_3, 0};
        caps_t empty = {0}, after;
        if (capset(&header, empty)) abort();
        read_caps(0, after);
        ok = !memcmp(empty, after, sizeof empty);
        if (!ok) abort();'''


def checks():
    yield from capabilities()
    for kind in ('uid', 'gid'):
        start = f'''
            {kind}_t own = get{kind}(), missing = own == 1025 ? 1026 : 1025;
            if (!same_{kind}(own)) abort();
            errno = 0;'''
        for prefix, fields in [('', ['all']), ('e', ['effective']), ('re', ['real', 'effective']),
                               ('res', ['real', 'effective', 'saved'])]:
            name = 'set' + prefix + kind
            args = ['own'] * len(fields)
            yield name, 'current mapped identity', start + f'''
                ok = !{name}({', '.join(args)}) && same_{kind}(own);'''
            if len(fields) > 1:
                keep = ', '.join(['-1'] * len(fields))
                yield name, 'preserve every slot with minus one', start + f'''
                    ok = !{name}({keep}) && same_{kind}(own);'''
            for index, field in enumerate(fields):
                invalid = args.copy()
                invalid[index] = 'missing'
                yield name, 'reject unmapped ' + field + ' ID atomically', start + f'''
                    ok = {name}({', '.join(invalid)}) == -1 && errno == EINVAL && same_{kind}(own);'''
        name = 'setfs' + kind
        for value in ('own', 'missing'):
            yield name, f'return previous ID for {value} and preserve filesystem identity', start + f'''
                ok = {name}({value}) == (int)own && {name}(-1) == (int)own && same_{kind}(own);'''
    for count in (0, 1):
        yield 'setgroups', f'denied list of length {count} preserves supplementary groups', f'ok = same_groups({count});'
