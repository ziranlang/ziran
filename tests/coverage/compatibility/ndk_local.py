"""CPU sets, local resolver data and checked formatted output."""


def declarations(*, capacity=6):
    yield '#include <stdarg.h>'
    yield '#include <netinet/in.h>'
    yield '#include <netdb.h>'
    yield '#include <sched.h>'
    yield '#ifdef __ANDROID__'
    yield 'extern uint16_t _getshort(const unsigned char *);'
    yield 'extern uint32_t _getlong(const unsigned char *);'
    yield 'extern void __putshort(uint16_t, unsigned char *);'
    yield 'extern void __putlong(uint32_t, unsigned char *);'
    for name in ('sprintf', 'snprintf', 'vsprintf', 'vsnprintf'):
        params = 'char *, ' + ('size_t, ' if 'snprintf' in name else '') + 'int, size_t, const char *, '
        params += 'va_list' if name.startswith('v') else '...'
        yield f'extern int real_{name}({params}) __asm__("__{name}_chk");'
        yield f'static int (*volatile checked_{name})({params}) = real_{name};'
        yield f'#define __{name}_chk checked_{name}'
    yield '#else'
    yield '#include <resolv.h>'
    yield '#endif'
    for name, sizes in [('vsprintf', '0, 6'), ('vsnprintf', f'4, 0, {capacity}')]:
        yield f'''static int test_{name}(char *dst, const char *fmt, ...) {{
            va_list args; va_start(args,fmt); int n = __{name}_chk(dst, {sizes}, fmt, args);
            va_end(args); return n;
        }}'''


def checks():
    for api in ('__sched_cpualloc', '__sched_cpucount', '__sched_cpufree'):
        for count in (1, 65, 1537):
            yield api, f'{count} CPUs, set, clear and cross boundary', f'''
                size_t n = CPU_ALLOC_SIZE({count}); cpu_set_t *set = CPU_ALLOC({count});
                if (!set) return 10;
                CPU_ZERO_S(n,set); ok = CPU_COUNT_S(n,set) == 0;
                CPU_SET_S(0,n,set); CPU_SET_S(8*n-1,n,set); CPU_SET_S(8*n,n,set);
                ok = ok && CPU_COUNT_S(n,set) == 2 && !CPU_ISSET_S(8*n,n,set) && CPU_ISSET_S(8*n-1,n,set);
                CPU_CLR_S(0,n,set); CPU_CLR_S(0,n,set);
                ok = ok && !CPU_ISSET_S(0,n,set) && CPU_COUNT_S(n,set) == 1;
                CPU_FREE(set);'''
    for name, end in [('in6addr_any', 0), ('in6addr_loopback', 1)]:
        yield name, 'all 16 address bytes', f'''
            const volatile struct in6_addr *v = &{name}; ok = v->s6_addr[15] == {end};
            for (int i = 0; i < 15; i++) if (v->s6_addr[i]) ok = 0;'''
    for kind, size, expected in [('short', 2, '0x80feU'), ('long', 4, '0x80fe017fU')]:
        yield '_get' + kind, 'unaligned, high bit set', (
            f'unsigned char b[6] = {{9,128,254,1,127,9}}; ok = _get{kind}(b+1) == {expected};')
        yield '__put' + kind, 'unaligned with sentinels', (
            f'unsigned char b[6] = {{9,9,9,9,9,9}}, want[4] = {{128,254,1,127}}; '
            f'__put{kind}({expected},b+1); ok = b[0] == 9 && !memcmp(b+1,want,{size}) && b[{size+1}] == 9;')
    yield '__get_h_errno', 'resolver error independent of errno', '''
        int *(*volatile current)(void) = __get_h_errno; int *p = current(); int old = *p, saved = errno;
        errno = EDOM; *p = HOST_NOT_FOUND; ok = h_errno == HOST_NOT_FOUND && errno == EDOM;
        h_errno = TRY_AGAIN; ok = ok && current() == p && *p == TRY_AGAIN && errno == EDOM;
        *p = old; errno = saved;'''
    for op, call in [('sprintf', '__sprintf_chk(s,0,6,'), ('snprintf', '__snprintf_chk(s,4,0,6,'),
                     ('vsprintf', 'test_vsprintf(s,'), ('vsnprintf', 'test_vsnprintf(s,')]:
        expected = 'id7' if 'snprintf' in op else 'id7:x'
        yield '__' + op + '_chk', 'format arguments and check required length and tail', (
            f'char s[8] = "zzzzzzz"; ok = {call}"id%d:%s",7,"x") == 5 && '
            f'!strcmp(s,"{expected}") && s[{len(expected)+1}] == 122;')
