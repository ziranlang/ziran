"""Read the ABI data exports and exercise them through libc operations."""


def declarations():
    yield '''#include <ctype.h>
#include <stdint.h>
#include <stdio_ext.h>
#include <threads.h>
#include <unistd.h>
#include <sched.h>
#ifdef __BIONIC__
/* FILE became opaque at API 23. The legacy ELF array still holds the
 * three streams. Use the ABI stride and verify every address before I/O. */
extern unsigned char __sF[];
static FILE *standard(int i){
    return (FILE *)(__sF+i*(sizeof(void *)==8?152:84));
}
#else
static FILE *standard(int i){return &__sF[i];}
#endif
static int classification(int c){
    int mask=(isupper(c)?1:0)|(islower(c)?2:0)|(isdigit(c)?4:0)|(isspace(c)?8:0)|
             (ispunct(c)?16:0)|(iscntrl(c)?32:0)|((isxdigit(c)&&!isdigit(c))?64:0)|(c==' '?128:0);
    return (unsigned char)_ctype_[1+c]==mask;
}'''


def checks():
    yield '_ctype_', 'EOF slot and ASCII flag constants', '''
        ok=_ctype_ && !_ctype_[0] && _CTYPE_U==1 && _CTYPE_L==2 && _CTYPE_D==4 &&
           _CTYPE_S==8 && _CTYPE_P==16 && _CTYPE_C==32 && _CTYPE_X==64 && _CTYPE_B==128;'''
    for start in range(0, 256, 16):
        yield '_ctype_', f'classification of bytes {start} to {start+15}', f'''
            ok=1;for(int c={start};c<{start+16};c++)if(!classification(c))ok=0;'''
    for c, mask in [(0, 32), (9, 40), (32, 136), (33, 16), (48, 4), (65, 65), (71, 1), (97, 66),
                    (103, 2), (127, 32), (128, 0), (255, 0)]:
        yield '_ctype_', f'raw mask for {c}', f'ok=(unsigned char)_ctype_[{c+1}]=={mask};'
    for i, stream in enumerate(('stdin', 'stdout', 'stderr')):
        yield '__sF', f'{stream} address and file descriptor', f'''
            FILE *f=standard({i});ok=f=={stream} && fileno(f)=={i} && !ferror(f) && !feof(f);'''
        yield '__sF', f'{stream} shares caller locking state', f'''
            FILE *f=standard({i});if(f!={stream})return 80;
            int old=__fsetlocking(f,FSETLOCKING_BYCALLER);
            ok=old==FSETLOCKING_INTERNAL && __fsetlocking({stream},FSETLOCKING_QUERY)==FSETLOCKING_BYCALLER &&
               __fsetlocking({stream},old)==FSETLOCKING_BYCALLER && __fsetlocking(f,FSETLOCKING_QUERY)==old;'''
    for c in (0, 65, 255):
        yield '__sF', f'stdin pushback byte {c}', f'''
            FILE *f=standard(0);ok=f==stdin && ungetc({c},f)=={c} && fgetc(stdin)=={c} && !feof(f);'''
    for n in (1, 2, 31):
        yield 'thrd_yield', f'preserve thread, error and scheduling policy across {n} yields', f'''
            thrd_t before=thrd_current();int tid=gettid(),policy=sched_getscheduler(0);
            errno=57;for(int i=0;i<{n};i++)thrd_yield();
            ok=errno==57 && tid==gettid() && policy>=0 && policy==sched_getscheduler(0) &&
               thrd_equal(before,thrd_current());'''
    yield 'thrd_yield', 'preserve thread-specific storage', '''
        tss_t key;int local=27;
        if(tss_create(&key,NULL)!=thrd_success || tss_set(key,&local)!=thrd_success)return 81;
        thrd_yield();ok=tss_get(key)==&local && local==27;tss_delete(key);'''
