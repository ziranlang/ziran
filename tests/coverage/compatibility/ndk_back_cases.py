"""Window ownership, bytes consumed, callback failures and stream reuse."""

import zlib


# Pin raw fixtures so that building the probe does not depend on encoder choices.
FIXED = bytes.fromhex('4b4c4a4e4c4a5600e294d4b474aec451eef0e20200')
DYNAMIC = bytes.fromhex('edc7310d00200c00b01f1558db06c3bf03b041d2a347232bb2e6b3769f11'
                        'aaaaaaaaaaaaaaaaaaaaaaaaaaaafa672f')


def declarations():
    yield '#include <zlib.h>'
    for name, data, count in [('fixed', FIXED, 32), ('dynamic', DYNAMIC, 512)]:
        if zlib.decompress(data, -15) != b'abcabc abcdefg\n' * count:
            raise ValueError(f'Unexpected raw stream for {name}')
        yield f'static Bytef {name}_data[]={{' + ','.join(map(str, data)) + ',91,92};'
    yield r'''static Bytef window[32768], stored[]={1,3,0,252,255,'a','b','c',91,92};
    struct reader { Bytef *data; unsigned count, step, cursor, calls; };
    struct writer { unsigned capacity, written, calls, reject, bad; };
    static unsigned take(void *state, Bytef **part) {
        struct reader *r=state;
        unsigned n=r->count-r->cursor;
        if (n>r->step) n=r->step;
        *part=r->data+r->cursor;
        r->cursor+=n;
        r->calls++;
        return n;
    }
    static int emit(void *state, Bytef *data, unsigned len) {
        struct writer *w=state;
        if (data!=window || !len || len>w->capacity || w->written%w->capacity) w->bad=1;
        for (unsigned i=0;i<len;i++) {
            if (data[i]!="abcabc abcdefg\n"[(i+w->written)%15]) w->bad=1;
        }
        w->written+=len;
        w->calls++;
        return w->reject==w->calls;
    }
    struct counts { int alloc, release, fail; };
    static voidpf allocate(voidpf opaque, uInt n, uInt size) {
        struct counts *c=opaque;
        c->alloc++;
        return c->fail ? NULL : calloc(n,size);
    }
    static void release(voidpf opaque, voidpf p) {
        struct counts *c=opaque;
        c->release++;
        free(p);
    }
    static int decode(z_stream *s, Bytef *data, unsigned length, unsigned first, unsigned step,
                      unsigned capacity, unsigned expected) {
        struct reader r={data,length,step,first,0};
        struct writer w={capacity,0,0,0,0};
        s->next_in=first ? data : NULL;
        s->avail_in=first;
        s->total_in=39; s->total_out=21;
        int code=inflateBack(s,take,&r,emit,&w);
        return code==Z_STREAM_END && !s->msg && s->next_in==data+length-2 &&
               r.cursor==length-2+s->avail_in && (r.calls!=0)==(first<length-2) &&
               !w.bad && w.written==expected && w.calls==(expected+capacity-1)/capacity &&
               s->total_in==39 && s->total_out==21;
    }'''


def checks():
    for bits in (7, 8, 9, 14, 15, 16):
        valid = 8 <= bits <= 15
        result = ('rc==Z_OK && s.state && s.zalloc && s.zfree && !s.msg && inflateBackEnd(&s)==Z_OK'
                  if valid else 'rc==Z_STREAM_ERROR && !s.state && !s.zalloc && !s.zfree')
        yield 'inflateBackInit_', f'window bits {bits}', f'''
            z_stream s={{0}}; int rc=inflateBackInit(&s,{bits},window); ok={result};'''
    for args, error in [('NULL,15,window,ZLIB_VERSION,sizeof s', 'Z_STREAM_ERROR'),
                        ('&s,15,NULL,ZLIB_VERSION,sizeof s', 'Z_STREAM_ERROR'),
                        ('&s,15,window,NULL,sizeof s', 'Z_VERSION_ERROR'),
                        ('&s,15,window,"2",sizeof s', 'Z_VERSION_ERROR'),
                        ('&s,15,window,ZLIB_VERSION,sizeof s-1', 'Z_VERSION_ERROR')]:
        yield 'inflateBackInit_', 'invalid ' + args, f'''
            z_stream s={{0}}; ok=inflateBackInit_({args})=={error} && !s.state;'''
    yield 'inflateBackInit_', 'allocation failure', '''
        z_stream s={0}; struct counts c={0,0,1}; s.zalloc=allocate; s.zfree=release; s.opaque=&c;
        ok=inflateBackInit(&s,15,window)==Z_MEM_ERROR && !s.state && c.alloc==1 && !c.release;'''
    yield 'inflateBackEnd', 'custom allocator release exactly once', '''
        z_stream s={0}; struct counts c={0}; s.zalloc=allocate; s.zfree=release; s.opaque=&c;
        ok=inflateBackInit(&s,15,window)==Z_OK && c.alloc==1 && !c.release &&
           inflateBackEnd(&s)==Z_OK && !s.state && c.release==1 &&
           inflateBackEnd(&s)==Z_STREAM_ERROR && c.release==1;'''
    yield 'inflateBackEnd', 'uninitialized and null stream', '''
        z_stream s={0}; ok=inflateBackEnd(&s)==Z_STREAM_ERROR && inflateBackEnd(NULL)==Z_STREAM_ERROR;'''
    yield 'inflateBack', 'uninitialized and null stream', '''
        z_stream s={0}; ok=inflateBack(&s,take,NULL,emit,NULL)==Z_STREAM_ERROR &&
                           inflateBack(NULL,take,NULL,emit,NULL)==Z_STREAM_ERROR;'''
    for name, length in [('stored', 3), ('fixed_data', 480), ('dynamic_data', 7680)]:
        for bits, first, step in [(8, '0', 1), (9, '2', 5), (15, 'sizeof ' + name, 1)]:
            yield 'inflateBack', f'{name} window {bits} initial {first} step {step}', f'''
                z_stream s={{0}}; if(inflateBackInit(&s,{bits},window)) return 2;
                ok=decode(&s,{name},sizeof {name},{first},{step},1u<<{bits},{length});
                if(inflateBackEnd(&s)) return 3;'''
    yield 'inflateBack', 'reuse across two raw streams', '''
        z_stream s={0}; if(inflateBackInit(&s,8,window)) return 4;
        ok=decode(&s,fixed_data,sizeof fixed_data,0,7,256,480) &&
           decode(&s,stored,sizeof stored,1,8,256,3);
        if(inflateBackEnd(&s)) return 5;'''
    for n in (0, 3, 7):
        yield 'inflateBack', f'input callback ended at {n}', f'''
            z_stream s={{0}}; if(inflateBackInit(&s,8,window)) return 6;
            struct reader r={{stored,{n},1,0,0}}; struct writer w={{256,0,0,0,0}};
            ok=inflateBack(&s,take,&r,emit,&w)==Z_BUF_ERROR && !s.next_in && !s.avail_in &&
               !s.msg && !w.bad && w.written=={max(0,n-5)} && r.calls=={n+1};
            if(inflateBackEnd(&s)) return 7;'''
    for reject in (1, 2):
        yield 'inflateBack', f'output callback rejected window {reject}', f'''
            z_stream s={{0}}; if(inflateBackInit(&s,8,window)) return 8;
            struct reader r={{fixed_data,sizeof fixed_data,100,0,0}}; struct writer w={{256,0,0,{reject},0}};
            ok=inflateBack(&s,take,&r,emit,&w)==Z_BUF_ERROR && s.next_in && !s.msg &&
               !w.bad && w.calls=={reject} && w.written=={256 if reject==1 else 480};
            if(inflateBackEnd(&s)) return 9;'''
    for data, message in [('7', 'invalid block type'), ('1,3,0,253,255', 'invalid stored block lengths'),
                          ('3,3', 'invalid distance too far back')]:
        yield 'inflateBack', message, f'''
            z_stream s={{0}}; if(inflateBackInit(&s,8,window)) return 10;
            Bytef broken[]={{{data}}};struct reader r={{broken,sizeof broken,1,0,0}};
            struct writer w={{256,0,0,0,0}};
            ok=inflateBack(&s,take,&r,emit,&w)==Z_DATA_ERROR && !w.calls && s.msg &&
               !strcmp(s.msg,"{message}") && s.next_in==broken+sizeof broken && !s.avail_in;
            if(inflateBackEnd(&s))return 11;'''
    for size in (10, 35, 36, 40):
        expected = ('rc==Z_BUF_ERROR && !s.next_in && !s.msg' if size < 36 else
                    'rc==Z_DATA_ERROR && s.next_in==broken+36 && s.msg && '
                    '!strcmp(s.msg,"invalid code -- missing end-of-block")')
        yield 'inflateBack', f'empty code alphabet, {size} bytes', f'''
            z_stream s={{0}}; if(inflateBackInit(&s,8,window)) return 12;
            Bytef broken[{size}]={{5}}; struct reader r={{broken,sizeof broken,1,0,0}};
            struct writer w={{256,0,0,0,0}};
            int rc=inflateBack(&s,take,&r,emit,&w);
            ok={expected} && !w.calls && !s.avail_in && r.cursor=={min(size,36)};
            if(inflateBackEnd(&s)) return 13;'''
