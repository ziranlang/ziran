"""Alignment, bounds, preservation and ownership of Android heap blocks."""


def declarations():
    yield '#include <malloc.h>'
    yield '#include <stdint.h>'
    yield r'''static int exercise(unsigned char *p, size_t alignment, size_t size) {
    if (!p) return 0;
    int ok=((uintptr_t)p & (alignment-1))==0;
    for(size_t i=0;i<size;i++) p[i]=(unsigned char)(i*11+17);
    unsigned char *grown=realloc(p,size+37);
    if(!grown){free(p);return 0;}
    for(size_t i=0;i<size;i++) if(grown[i]!=(unsigned char)(i*11+17)) ok=0;
    memset(grown+size,31,37);
    unsigned char *small=realloc(grown,7);
    if(!small){free(grown);return 0;}
    for(size_t i=0;i<7;i++) if(small[i]!=(i<size ? (unsigned char)(i*11+17) : 31)) ok=0;
    free(small);
    return ok;
}
static unsigned char *obtain(int which, size_t alignment, size_t n){
    if(which==0) return aligned_alloc(alignment,n);
    if(which==1) return memalign(alignment,n);
    void *p=NULL;
    if(posix_memalign(&p,alignment,n)) return NULL;
    return p;
}
static int interleave(int which) {
    unsigned char *p[97];
    int ok=1;
    for(int i=0;i<97;i++) {
        unsigned a=16u<<(i%5);
        p[i]=i%7 ? obtain(which,a,256) : malloc(256);
        if(!p[i]) return 0;
        if(i%7 && ((uintptr_t)p[i] & (a-1))) ok=0;
        memset(p[i],i,256);
    }
    for(int i=0;i<97;i++) {
        int j=(i*41)%97;
        for(int k=0;k<256;k++) if(p[j][k]!=j) ok=0;
        free(p[j]);
        free(NULL);
    }
    return ok;
}'''


def checks():
    for which, name in enumerate(('aligned_alloc', 'memalign', 'posix_memalign')):
        for alignment in (1, 2, 4, 8, 16, 32, 64, 256, 1024, 4096):
            if which == 2 and alignment < 8:
                continue
            for n in ((0, alignment, alignment*2) if which == 0 else (0, 1, 37, 279)):
                yield name, f'align {alignment}, resize from {n}', (
                    f'ok=exercise(obtain({which},{alignment},{n}),{alignment},{n});')
        yield name, 'mixed ordinary and aligned blocks, permuted free order', f'ok=interleave({which});'
        yield name, 'shrink aligned block and preserve prefix', f'''
            unsigned char *p=obtain({which},64,128);
            if(!p) return 4;
            memset(p,83,128);
            unsigned char *q=realloc(p,13);
            if(!q) return 5;
            ok=1;
            for(int i=0;i<13;i++) if(q[i]!=83) ok=0;
            free(q);'''
        yield name, 'resize nonempty block to zero', f'''
            void *p=obtain({which},64,128);
            if(!p) return 6;
            void *q=realloc(p,0);
            ok=q==NULL;
            free(q);'''
    for a in (0, 3, 5, 6, 7, 9, 15, 17, 24, 33, 63, 65, 4097):
        power = 1 << max(0, (a-1).bit_length())
        yield 'memalign', f'round alignment {a} up', f'ok=exercise(memalign({a},37),{power},37);'
        yield 'aligned_alloc', f'reject alignment {a}', f'''
            errno=55;void *p=aligned_alloc({a},{a*2});ok=!p && errno==EINVAL;free(p);'''
    for a in (2, 8, 16, 64, 4096):
        yield 'aligned_alloc', f'size not divisible by {a}', f'''
            errno=55;void *p=aligned_alloc({a},{a+1});ok=!p && errno==EINVAL;free(p);'''
    for a in ('0', '1', '2', 'sizeof(void *)/2', '3', '6', '9', '12', '24', '31', '2047'):
        yield 'posix_memalign', f'invalid alignment {a} leaves pointer and errno', f'''
            int marker=7;void *p=&marker;errno=55;
            int rc=posix_memalign(&p,{a},64);ok=rc==EINVAL && p==&marker && errno==55;'''
    yield 'posix_memalign', 'native pointer width', '''
        void *p=NULL;int rc=posix_memalign(&p,sizeof(void *),33);
        ok=rc==0 && exercise(p,sizeof(void *),33);'''
