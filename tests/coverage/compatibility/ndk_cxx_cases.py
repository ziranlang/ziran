"""Exercise allocation pairs, nothrow and static initialization guard transitions."""


def declarations():
    yield '''#include <stdint.h>
/* Record the deallocation before forwarding to the actual allocator.
 * Bionic links with --wrap=free. The image wraps only calls in cxxabi.h. */
static uintptr_t watched;
static unsigned releases;
#ifdef __BIONIC__
extern void __real_free(void *);
#else
#define __real_free free
#endif
void __wrap_free(void *p){
    if(watched && (uintptr_t)p==watched)releases++;
    __real_free(p);
}
#ifdef __BIONIC__
#if defined(__arm__)
typedef uint32_t guard_type;
#else
typedef uint64_t guard_type;
#endif
extern void __cxa_pure_virtual(void);
extern int __cxa_guard_acquire(guard_type *);
extern void __cxa_guard_release(guard_type *);
extern void __cxa_guard_abort(guard_type *);
extern const unsigned char _ZSt7nothrow;
#ifndef __LP64__
#define _Znwm _Znwj
#define _Znam _Znaj
#define _ZnwmRKSt9nothrow_t _ZnwjRKSt9nothrow_t
#define _ZnamRKSt9nothrow_t _ZnajRKSt9nothrow_t
#endif
extern void *_Znwm(size_t);
extern void *_Znam(size_t);
extern void *_ZnwmRKSt9nothrow_t(size_t,const void *);
extern void *_ZnamRKSt9nothrow_t(size_t,const void *);
extern void _ZdlPv(void *);
extern void _ZdaPv(void *);
extern void _ZdlPvRKSt9nothrow_t(void *,const void *);
extern void _ZdaPvRKSt9nothrow_t(void *,const void *);
#else
#define free __wrap_free
#include <cxxabi.h>
#undef free
typedef __guard guard_type;
#endif
static void normal_exit(void){fputs("normal exit",stderr);fflush(stderr);}
static int intact(unsigned char *p,size_t n,unsigned char byte){
    for(size_t i=0;i<n;i++)if(p[i]!=byte)return 0;
    return 1;
}'''


def checks():
    yield '_ZSt7nothrow', 'zero initialized tag survives both nothrow operations', '''
        const unsigned char *tag=&_ZSt7nothrow;
        int initial=*tag;
        void *a=_ZnwmRKSt9nothrow_t(8,tag),*b=_ZnamRKSt9nothrow_t(8,tag);
        ok=!initial && a && b && a!=b && tag==&_ZSt7nothrow;
        _ZdlPvRKSt9nothrow_t(a,tag);_ZdaPvRKSt9nothrow_t(b,tag);
        ok=ok && !*tag;'''
    for new, delete in [('_Znwm', '_ZdlPv'), ('_Znam', '_ZdaPv')]:
        for suffix, tag in [('', ''), ('RKSt9nothrow_t', ',&_ZSt7nothrow')]:
            allocate, release = new+suffix, delete+suffix
            for n in (0, 1, 15, 16, 31, 257, 4097):
                yield allocate, f'independent live allocations of size {n}', f'''
                    /* Bionic can set errno when it maps a fresh size class.
                     * Check storage on first use and errno on reuse. */
                    size_t n={n};
                    unsigned char *a={allocate}(n{tag}),*b={allocate}(n{tag});
                    if(!a || !b || a==b)return 80;
                    memset(a,17,n);memset(b,42,n);
                    if(!intact(a,n,17) || !intact(b,n,42))return 87;
                    {release}(b{tag});{release}(a{tag});errno=71;
                    unsigned char *p={allocate}(n{tag}),*q={allocate}(n{tag});
                    if(!p || !q || p==q)return 81;
                    ok=errno==71 && !((uintptr_t)p%sizeof(void *)) && !((uintptr_t)q%sizeof(void *));
                    memset(p,93,n);memset(q,213,n);
                    ok=ok && intact(p,n,93) && intact(q,n,213);
                    {release}(q{tag});ok=ok && intact(p,n,93);{release}(p{tag});'''
            if suffix:
                yield allocate, 'impossible size returns null and ENOMEM', f'''
                    errno=71;void *p={allocate}(SIZE_MAX{tag});ok=!p && errno==ENOMEM;
                    if(p){release}(p{tag});'''
            yield release, 'null is accepted and preserves errno', f'''
                errno=71;{release}(NULL{tag});ok=errno==71;'''
            for n in (0, 1, 32, 4097):
                yield release, f'forward exactly one deallocation of size {n}', f'''
                    size_t n={n};unsigned char *p={allocate}(n{tag}),*q={allocate}(n{tag});
                    if(!p || !q || p==q)return 82;
                    memset(q,63,n);releases=0;watched=(uintptr_t)p;errno=71;
                    {release}(p{tag});ok=errno==71 && releases==1 && intact(q,n,63);
                    watched=(uintptr_t)q;{release}(q{tag});watched=0;ok=ok && releases==2;'''
    for cycles in (1, 2, 19):
        yield '__cxa_guard_acquire', f'first use and {cycles} later calls', f'''
            guard_type g=0;int count=0;errno=71;
            for(int i=0;i<={cycles};i++)if(__cxa_guard_acquire(&g)){{count++;__cxa_guard_release(&g);}}
            ok=count==1 && g==1 && errno==71;'''
        yield '__cxa_guard_abort', f'retry after {cycles} aborted initializations', f'''
            guard_type g=0;errno=71;ok=1;
            for(int i=0;i<{cycles};i++){{
                if(__cxa_guard_acquire(&g)!=1 || !g || (g&1))return 83;
                __cxa_guard_abort(&g);if(g || errno!=71)return 84;
            }}
            ok=__cxa_guard_acquire(&g)==1;__cxa_guard_release(&g);ok=ok && g==1;'''
        yield '__cxa_guard_release', f'independent guards with {cycles} readbacks', f'''
            guard_type g[4]={{73,0,0,89}};errno=71;
            if(__cxa_guard_acquire(&g[1])!=1 || __cxa_guard_acquire(&g[2])!=1)return 85;
            __cxa_guard_release(&g[1]);ok=g[1]==1 && g[2] && !(g[2]&1);
            __cxa_guard_abort(&g[2]);
            for(int i=0;i<{cycles};i++)if(__cxa_guard_acquire(&g[1]))return 86;
            ok=ok && !g[2] && g[0]==73 && g[3]==89 && errno==71;'''
