"""Observe page boundaries, data lifetime and errors on private mappings."""


def declarations():
    yield '#include <stdint.h>'
    yield '#include <fcntl.h>'
    yield '#include <unistd.h>'
    yield '#include <sys/mman.h>'
    yield '''
#define RW (PROT_READ|PROT_WRITE)
#define PRIVATE_ANON (MAP_PRIVATE|MAP_ANONYMOUS)
static int all_bytes(unsigned char *p,size_t n,int value){
    for(size_t i=0;i<n;i++)if(p[i]!=value)return 0;
    return 1;
}'''


START = '''
    size_t page=getpagesize();
    unsigned char *p=mmap(NULL,page*3,RW,PRIVATE_ANON,-1,0);
    if(p==MAP_FAILED)return 90;
    memset(p,17,page);memset(p+page,29,page);memset(p+2*page,43,page);
    errno=71;'''
END = '''
    if(munmap(p,page*3))return 91;'''
FILE = '''
    size_t page=getpagesize();
    int fd=memfd_create("mapping",MFD_CLOEXEC);
    if(fd<0 || ftruncate(fd,2*page) || pwrite(fd,"abcd",4,page)!=4 || lseek(fd,9,SEEK_SET)!=9)return 92;'''


def checks():
    for name in ('mmap', 'mmap64'):
        for n in ('1', 'page-1', 'page', 'page+1', '3*page+3'):
            yield name, 'zeroed anonymous bytes and distinct pages ' + n, f'''
                size_t page=getpagesize(),n={n};
                unsigned char *a={name}(NULL,n,RW,PRIVATE_ANON,-1,0);
                unsigned char *b={name}(NULL,n,RW,PRIVATE_ANON,-1,0);
                if(a==MAP_FAILED || b==MAP_FAILED)return 93;
                ok=a!=b && !((uintptr_t)a%page) && !((uintptr_t)b%page) && all_bytes(a,n,0);
                memset(a,105,n);ok=ok && all_bytes(b,n,0) && all_bytes(a,n,105);
                if(munmap(a,n) || munmap(b,n))return 94;'''
        for size, flags, offset, error in [('0', 'PRIVATE_ANON', 0, 'EINVAL'),
                                            ('page', 'MAP_ANONYMOUS', 0, 'EINVAL'),
                                            ('page', 'MAP_PRIVATE', 0, 'EBADF'),
                                            ('page', 'PRIVATE_ANON', 1, 'EINVAL')]:
            yield name, f'reject {size} {flags} offset {offset}', f'''
                size_t page=getpagesize();errno=71;
                ok={name}(NULL,{size},RW,{flags},-1,{offset})==MAP_FAILED && errno=={error};'''
        yield name, 'private file bytes at offset survive close without writeback', FILE + f'''
            unsigned char *a={name}(NULL,page,RW,MAP_PRIVATE,fd,page);
            unsigned char *b={name}(NULL,page,RW,MAP_PRIVATE,fd,page);
            if(a==MAP_FAILED || b==MAP_FAILED)return 95;
            char buf[4];a[1]='!';
            ok=!memcmp(a,"a!cd",4) && !memcmp(b,"abcd",4) && lseek(fd,0,SEEK_CUR)==9 &&
               pread(fd,buf,4,page)==4 && !memcmp(buf,"abcd",4);
            if(close(fd))return 96;
            ok=ok && !memcmp(a,"a!cd",4) && !memcmp(b,"abcd",4) && all_bytes(b+4,page-4,0);
            if(munmap(a,page) || munmap(b,page))return 97;'''
    for addr, length in [('p+1', 'page'), ('p', '0')]:
        yield 'munmap', f'invalid {addr} size {length} keeps original data', START + f'''
            ok=munmap({addr},{length})==-1 && errno==EINVAL && p[0]==17 && p[page]==29;''' + END
    yield 'munmap', 'unmap an interior page twice, preserve both neighbors', START + '''
        ok=!munmap(p+page,1) && !munmap(p+page,page) && msync(p,3*page,MS_SYNC)==-1 &&
           errno==ENOMEM && all_bytes(p,page,17) && all_bytes(p+2*page,page,43);''' + END
    yield 'munmap', 'unmap outer pages before middle', START + '''
        ok=!munmap(p,page) && !munmap(p+2*page,page) && all_bytes(p+page,page,29) &&
           !msync(p+page,page,MS_SYNC) && !munmap(p+page,page);'''
    for flags in ('0', 'MS_ASYNC', 'MS_SYNC', 'MS_INVALIDATE', 'MS_SYNC|MS_INVALIDATE'):
        yield 'msync', 'private edits remain private ' + flags, FILE + f'''
            unsigned char *p=mmap(NULL,page,RW,MAP_PRIVATE,fd,page);
            if(p==MAP_FAILED)return 98;
            char buf[4];p[2]='?';
            ok=!msync(p,4,{flags}) && !memcmp(p,"ab?d",4) && pread(fd,buf,4,page)==4 &&
               !memcmp(buf,"abcd",4);
            if(close(fd)||munmap(p,page))return 99;'''
    for address, flags in [('p+1', 'MS_SYNC'), ('p', 'MS_ASYNC|MS_SYNC'), ('p', '128')]:
        yield 'msync', f'invalid {address} flags {flags}', START + f'''
            ok=msync({address},page,{flags})==-1 && errno==EINVAL && p[0]==17;''' + END
    for name, prefix in [('madvise', ''), ('posix_madvise', 'POSIX_')]:
        for hint in ('NORMAL', 'RANDOM', 'SEQUENTIAL', 'WILLNEED', 'DONTNEED'):
            byte = 0 if name == 'madvise' and hint == 'DONTNEED' else 29
            yield name, 'advise one interior page ' + hint, START + f'''
                ok=!{name}(p+page,1,{prefix}MADV_{hint}) && errno==71 && all_bytes(p,page,17) &&
                   all_bytes(p+page,page,{byte}) && all_bytes(p+page*2,page,43);''' + END
        for address, hint in [('p+1', prefix + 'MADV_NORMAL'), ('p', '65535')]:
            result = '==-1 && errno==EINVAL' if not prefix else '==EINVAL && errno==71'
            yield name, f'invalid {address} advice {hint}', START + f'''
                ok={name}({address},page,{hint}){result} && p[0]==17;''' + END
    yield 'madvise', 'discard private edits and read original file bytes', FILE + '''
        unsigned char *p=mmap(NULL,page,RW,MAP_PRIVATE,fd,page);
        if(p==MAP_FAILED || close(fd))return 100;
        memset(p,123,page);
        ok=!madvise(p,page,MADV_DONTNEED) && !memcmp(p,"abcd",4) && all_bytes(p+4,page-4,0);
        if(munmap(p,page))return 101;'''
    for address, size, flags in [('p+1', 'page', '0'), ('p', '0', '0'), ('p', 'page', '128')]:
        yield 'mremap', f'invalid {address} size {size} flags {flags}', START + f'''
            ok=mremap({address},page*3,{size},{flags})==MAP_FAILED && errno==EINVAL &&
               p[0]==17 && p[page]==29 && p[2*page]==43;''' + END
    yield 'mremap', 'shrink in place, then grow with relocation allowed', START + '''
        unsigned char *a=mremap(p,3*page,page+1,0);
        if(a==MAP_FAILED)return 102;
        ok=a==p && all_bytes(a,page,17) && all_bytes(a+page,page,29);
        unsigned char *b=mremap(a,2*page,5*page,MREMAP_MAYMOVE);
        if(b==MAP_FAILED)return 103;
        ok=ok && all_bytes(b,page,17) && all_bytes(b+page,page,29) && all_bytes(b+2*page,3*page,0);
        if(munmap(b,5*page))return 104;'''
    yield 'mremap', 'grow a file mapping after closing its descriptor', FILE + '''
        unsigned char *p=mmap(NULL,page,RW,MAP_PRIVATE,fd,0);
        if(p==MAP_FAILED || close(fd))return 105;
        p[1]=53;
        unsigned char *q=mremap(p,page,page*2,MREMAP_MAYMOVE);
        if(q==MAP_FAILED)return 106;
        ok=q[1]==53 && !memcmp(q+page,"abcd",4) && all_bytes(q+page+4,page-4,0);
        if(munmap(q,2*page))return 107;'''
    yield 'mremap', 'relocate an interior page independently of both neighbors', START + '''
        unsigned char *q=mremap(p+page,page,page*2,MREMAP_MAYMOVE);
        if(q==MAP_FAILED)return 108;
        ok=all_bytes(q,page,29) && all_bytes(q+page,page,0) && all_bytes(p,page,17) &&
           all_bytes(p+page*2,page,43) && msync(p+page,page,MS_SYNC)==-1 && errno==ENOMEM;
        if(munmap(q,2*page))return 109;''' + END
    yield 'madvise', 'discard across a hole acts on both mapped pages', START + '''
        if(munmap(p+page,page))return 110;
        ok=madvise(p,page*3,MADV_DONTNEED)==-1 && errno==ENOMEM &&
           all_bytes(p,page,0) && all_bytes(p+page*2,page,0);''' + END
    yield 'madvise', 'discard reads the retained inode after descriptor reuse', FILE + '''
        unsigned char *p=mmap(NULL,page,RW,MAP_PRIVATE,fd,page);
        if(p==MAP_FAILED)return 111;
        p[2]='!';
        if(pwrite(fd,"next",4,page)!=4 || close(fd))return 112;
        int other=memfd_create("other",0);
        if(other!=fd || pwrite(other,"late",4,page)!=4)return 113;
        ok=!memcmp(p,"ab!d",4) && !madvise(p,page,MADV_DONTNEED) && !memcmp(p,"next",4);
        if(munmap(p,page) || close(other))return 114;'''
    yield 'posix_madvise', 'hole returns the error number without modifying errno', START + '''
        if(munmap(p+page,page))return 115;
        errno=71;ok=posix_madvise(p,page*3,POSIX_MADV_RANDOM)==ENOMEM && errno==71;''' + END
