"""Exercise raw mapping offsets, lifetime and errors on LP32 Bionic."""

import ndk_mapping_cases


def declarations():
    yield from ndk_mapping_cases.declarations()
    yield '''#ifdef __ANDROID__
    void *__mmap2(void *, size_t, int, int, int, size_t);
    #endif'''


def checks():
    for size, offset in [('1', 0), ('page-1', 1), ('page', 0), ('page+3', 7)]:
        yield '__mmap2', f'independent anonymous length {size} offset {offset}', f'''
            size_t page=getpagesize(), n={size};
            errno=EDOM;
            unsigned char *a=__mmap2(NULL,n,RW,PRIVATE_ANON,-1,{offset});
            unsigned char *b=__mmap2(NULL,n,RW,PRIVATE_ANON,-1,{offset});
            if(a==MAP_FAILED || b==MAP_FAILED)return 30;
            ok=errno==EDOM && a!=b && !((uintptr_t)a%page) && !((uintptr_t)b%page) &&
               all_bytes(a,n,0);
            memset(a,83,n);
            ok=ok && all_bytes(b,n,0) && all_bytes(a,n,83);
            if(munmap(a,n) || munmap(b,n))return 31;'''
    for length in ('4', 'page-1', 'page'):
        yield '__mmap2', 'private page offset and discard ' + length, ndk_mapping_cases.FILE + f'''
            size_t n={length};
            unsigned char *a=__mmap2(NULL,n,RW,MAP_PRIVATE,fd,page/4096);
            unsigned char *b=__mmap2(NULL,n,PROT_READ,MAP_PRIVATE,fd,page/4096);
            if(a==MAP_FAILED || b==MAP_FAILED)return 32;
            char buf[4];
            ok=!memcmp(a,"abcd",4) && all_bytes(a+4,n-4,0);
            a[2]='!';
            ok=ok && !memcmp(a,"ab!d",4) && !memcmp(b,"abcd",4) &&
               pread(fd,buf,4,page)==4 && !memcmp(buf,"abcd",4) && lseek(fd,0,SEEK_CUR)==9;
            if(close(fd))return 33;
            ok=ok && !memcmp(a,"ab!d",4) && !madvise(a,n,MADV_DONTNEED) && !memcmp(a,"abcd",4);
            if(munmap(a,n) || munmap(b,n))return 34;'''
    yield '__mmap2', 'zero offset spans consecutive file pages', ndk_mapping_cases.FILE + '''
        unsigned char *p=__mmap2(NULL,page+4,PROT_READ,MAP_PRIVATE,fd,0);
        if(p==MAP_FAILED || close(fd))return 35;
        ok=all_bytes(p,page,0) && !memcmp(p+page,"abcd",4);
        if(munmap(p,page+4))return 36;'''
    for size, flags, error in [('0', 'PRIVATE_ANON', 'EINVAL'),
                                ('4096', 'MAP_ANONYMOUS', 'EINVAL'),
                                ('4096', 'MAP_PRIVATE', 'EBADF')]:
        yield '__mmap2', f'reject length {size} flags {flags}', f'''
            errno=EDOM;
            ok=__mmap2(NULL,{size},RW,{flags},-1,0)==MAP_FAILED && errno=={error};'''
