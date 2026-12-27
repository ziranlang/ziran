"""Compare entropy API contracts without recording, replaying or seeding their bytes."""


def declarations():
    yield '''#include <stdint.h>
    #include <unistd.h>
    #include <sys/random.h>
    #include <resolv.h>
    static int guarded(unsigned char *buf, size_t n) {
        if (buf[0]!=83) return 0;
        for (size_t i=n+1;i<516;i++) if (buf[i]!=83) return 0;
        return 1;
    }'''


def requests(name, size, flags):
    call = {'getrandom': f'getrandom(buf+1,{size},{flags})=={size}',
            'getentropy': f'getentropy(buf+1,{size})==0',
            'arc4random_buf': f'(arc4random_buf(buf+1,{size}),1)'}[name]
    # Even a one-byte request can legitimately leave the original byte intact.
    # Compare multiple independent calls. Never require a particular random value.
    rounds = 12 if 0 < size < 8 else 2
    yield name, f'{size} bytes, flags {flags}', f'''
        unsigned char buf[516], first[516]; int changed=0; ok=1;
        for (int j=0;j<{rounds};j++) {{
            memset(buf,83,sizeof buf); errno=71;
            if (!({call}) || errno!=71 || !guarded(buf,{size})) ok=0;
            if (!j) memcpy(first,buf,sizeof buf);
            else if (memcmp(first,buf,sizeof buf)) changed=1;
        }}
        ok=ok && changed=={int(size>0)};'''


def checks():
    for name in ('arc4random_buf', 'getentropy', 'getrandom'):
        for size in (0, 1, 15, 16, 17, 255, 256):
            yield from requests(name, size, '0')
        if name != 'getentropy':
            yield from requests(name, 513, '0')
        else:
            for size in (257, 513):
                yield name, f'excess length {size}', f'''
                    unsigned char buf[516]; memset(buf,83,sizeof buf); errno=0;
                    ok=getentropy(buf+1,{size})==-1 && errno==EIO && guarded(buf,0);'''
    for flags in ('GRND_NONBLOCK', 'GRND_RANDOM', 'GRND_RANDOM|GRND_NONBLOCK',
                  'GRND_INSECURE', 'GRND_INSECURE|GRND_NONBLOCK'):
        yield from requests('getrandom', 32, flags)
    for flags in ('8', '0x80000000u', 'GRND_INSECURE|GRND_RANDOM', '7'):
        yield 'getrandom', 'invalid flags ' + flags, f'''
            unsigned char buf[516]; memset(buf,83,sizeof buf); errno=0;
            ok=getrandom(buf+1,32,{flags})==-1 && errno==EINVAL && guarded(buf,0);'''
    yield 'arc4random', 'return width and variation', '''
        uint32_t seen=0, common=UINT32_MAX; errno=63; ok=1;
        for (int i=0;i<96;i++) {
            uint32_t x=arc4random(); if (errno!=63) ok=0;
            seen|=x; common&=x;
        }
        ok=ok && seen==UINT32_MAX && common==0;'''
    yield '__res_randomid', 'unique identifiers in the first group', '''
        unsigned char used[4096]={0}; unsigned seen=0,common=65535; ok=1;
        for (unsigned i=0;i<512;i++) {
            unsigned x=res_randomid();
            if (x<32768 || x>65535) {ok=0; break;}
            seen|=x; common&=x;
            unsigned index=(x-32768)>>3, mask=1u<<(x&7);
            if (used[index]&mask) ok=0;
            used[index]|=mask;
        }
        ok=ok && seen==65535 && common==32768;'''
    for name, call in [('arc4random', 'arc4random()'), ('__res_randomid', 'res_randomid()')]:
        yield name, 'independent of seeded rand', f'''
            srand(515); int expected=rand(); srand(515);
            volatile unsigned value={call}; (void)value; ok=rand()==expected;'''
    for bound in (0, 1, 2, 3, 257, 65536, 2147483649, 4294967295):
        yield 'arc4random_uniform', f'upper bound {bound}', f'''
            unsigned bound={bound}u; errno=62; ok=1;
            unsigned first=arc4random_uniform(bound); int changed=0;
            if (first>=(bound?bound:1) || errno!=62) ok=0;
            for (int i=0;i<96;i++) {{
                unsigned x=arc4random_uniform(bound);
                if (x>=(bound?bound:1) || errno!=62) ok=0;
                if (x!=first) changed=1;
            }}
            ok=ok && changed==(bound>1);'''
