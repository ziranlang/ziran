"""Streaming encoder contracts. Compressed bytes may differ between encoders."""


def declarations():
    yield '#include <zlib.h>'
    yield '''static Bytef sample[]="abcabc abcdefg\\nabcabc abcdefg\\n";
    static Bytef output[512], history[32768];
    static void provide(z_stream *s, Bytef *src, unsigned count) {
        s->next_in=src; s->avail_in=count;
        s->next_out=output; s->avail_out=sizeof output;
    }
    static int matches(Bytef *src, uLong count, Bytef *expected, unsigned size) {
        Bytef plain[256]; uLong n=sizeof plain;
        return uncompress(plain,&n,src,count)==Z_OK && n==size && !memcmp(plain,expected,n);
    }
    static int encode(int level, int strategy, int flush, int step) {
        z_stream s={0};
        if (deflateInit2(&s,level,Z_DEFLATED,15,8,strategy)!=Z_OK) return 0;
        provide(&s,sample,15);
        int ok=deflate(&s,flush)==Z_OK && !s.avail_in && s.total_in==15 &&
               s.next_in==sample+15 && s.next_out==output+s.total_out &&
               s.total_out+s.avail_out==sizeof output && s.adler==adler32(1,sample,15);
        s.avail_in=15;
        int result=Z_OK;
        for(int i=0;i<128 && result==Z_OK;i++) {
            if(s.total_out+step>=sizeof output) {ok=0;break;}
            s.avail_out=step;
            Bytef *previous=s.next_out;
            result=deflate(&s,Z_FINISH);
            if(s.next_out!=previous+step-s.avail_out || s.next_out!=output+s.total_out) ok=0;
        }
        ok=ok && result==Z_STREAM_END && !s.avail_in && s.total_in==30 && s.next_in==sample+30 &&
            s.adler==adler32(1,sample,30) && matches(output,s.total_out,sample,30);
        return deflateEnd(&s)==Z_OK && ok;
    }
    static voidpf deny_alloc(voidpf opaque,uInt n,uInt size) {
        int *count=opaque; (*count)++; return NULL;
    }
    static void no_free(voidpf opaque,voidpf p) { int *count=opaque; *count+=100; }
    static int live;
    static voidpf tracked_alloc(voidpf opaque,uInt n,uInt size) {
        voidpf p=calloc(n,size); if(p && opaque==&live)live++; return p;
    }
    static void tracked_free(voidpf opaque,voidpf p) {
        if(p && opaque==&live)live--; free(p);
    }'''


def checks():
    yield 'zlibVersion', 'pinned Android compatibility version', '''
        const char *v=zlibVersion(); ok=v && !strcmp(v,ZLIB_VERSION) && !strcmp(v,"1.3.0.1-motley");'''
    for i, name in enumerate(('uInt', 'uLong', 'voidpf', 'z_off_t')):
        yield 'zlibCompileFlags', 'size of ' + name, f'''
            uLong code=(zlibCompileFlags()>>{2*i})&3;
            ok=code==(sizeof({name})==4?1:sizeof({name})==8?2:0);'''
    yield 'zlibCompileFlags', 'Android feature flags', 'ok=(zlibCompileFlags()>>8)==0;'
    start = 'z_stream s={0};'
    init = start + 'if(deflateInit(&s,6)!=Z_OK) return 21;'
    linked = init + 'provide(&s,sample,30);'
    finish = 'if(deflateEnd(&s)!=Z_OK)ok=0;'
    for level in (-2, -1, 0, 1, 6, 9, 10):
        call = start + f'int r=deflateInit(&s,{level});'
        condition = ('ok=r==Z_OK && s.state && s.zalloc && s.zfree && !s.msg && !s.total_in && '
                     '!s.total_out && s.data_type==Z_UNKNOWN && s.adler==1;' + finish
                     if -1 <= level <= 9 else 'ok=r==Z_STREAM_ERROR && !s.state;')
        yield 'deflateInit_', f'level {level}', call + condition
    for symbol, args in [('deflateInit_', '6'), ('deflateInit2_', '6,8,15,8,0')]:
        for label, version, size in [('null version', 'NULL', 'sizeof s'), ('wrong major', '"2"', 'sizeof s'),
                                     ('wrong size', 'ZLIB_VERSION', 'sizeof s-1')]:
            yield symbol, label, start + f'ok={symbol}(&s,{args},{version},{size})==Z_VERSION_ERROR && !s.state;'
        yield symbol, 'allocator failure', start + f'''
            int calls=0; s.opaque=&calls; s.zalloc=deny_alloc; s.zfree=no_free;
            ok={symbol}(&s,{args},ZLIB_VERSION,sizeof s)==Z_MEM_ERROR && calls==1 && !s.state;'''
    for bits in (-16, -15, -9, -8, 7, 8, 9, 15, 16, 24, 25, 31, 32, 47):
        valid = -15 <= bits <= -9 or 8 <= bits <= 15 or 25 <= bits <= 31
        test = (f'ok=r==Z_OK && s.adler=={int(bits<25)} && s.data_type==Z_UNKNOWN;' + finish
                if valid else 'ok=r==Z_STREAM_ERROR && !s.state;')
        yield 'deflateInit2_', f'window {bits}', start + f'int r=deflateInit2(&s,6,8,{bits},8,0);' + test
    for args in ('6,7,15,8,0', '6,8,15,0,0', '6,8,15,10,0', '6,8,15,8,-1', '6,8,15,8,5'):
        yield 'deflateInit2_', 'reject ' + args, start + f'ok=deflateInit2(&s,{args})==Z_STREAM_ERROR && !s.state;'
    for level in (-1, 0, 1, 6, 9):
        for strategy in range(5):
            yield 'deflate', f'level {level} strategy {strategy}', f'ok=encode({level},{strategy},Z_NO_FLUSH,7);'
    for flush in ('Z_PARTIAL_FLUSH', 'Z_SYNC_FLUSH', 'Z_FULL_FLUSH', 'Z_BLOCK'):
        for step in (1, 3, 80):
            yield 'deflate', f'{flush} then {step} output bytes', f'ok=encode(6,0,{flush},{step});'
    for label, setup, status in [('invalid flush', '', 'Z_STREAM_ERROR'), ('null output', 's.next_out=NULL;', 'Z_STREAM_ERROR'),
                                 ('null input', 's.next_in=NULL;', 'Z_STREAM_ERROR'), ('no output space', 's.avail_out=0;', 'Z_BUF_ERROR')]:
        flush = '9' if label == 'invalid flush' else 'Z_NO_FLUSH'
        yield 'deflate', label, linked + setup + f'ok=deflate(&s,{flush})=={status} && !s.total_in && !s.total_out;' + finish
    yield 'deflate', 'empty stream and sticky end', init + '''
        provide(&s,NULL,0); ok=deflate(&s,Z_FINISH)==Z_STREAM_END && s.total_out==8 &&
            matches(output,8,sample,0) && deflate(&s,Z_FINISH)==Z_STREAM_END && s.total_out==8;''' + finish
    yield 'deflate', 'repeated flush without progress', linked + '''
        ok=deflate(&s,Z_SYNC_FLUSH)==Z_OK && deflate(&s,Z_SYNC_FLUSH)==Z_BUF_ERROR &&
           s.msg && !strcmp(s.msg,"buffer error") && deflate(&s,Z_FINISH)==Z_STREAM_END;''' + finish
    for bits, mem, expected in [(15, 8, (13, 268, 4110, 65566, 1000317)), (-15, 8, (7, 262, 4104, 65560, 1000311)),
                                 (31, 8, (25, 280, 4122, 65578, 1000329)), (9, 8, (10, 296, 4642, 74118, 1130867)),
                                 (15, 1, (13, 276, 4271, 68137, 1039561))]:
        for n, value in zip((0, 255, 4096, 65535, 999999), expected, strict=True):
            yield 'deflateBound', f'window {bits} memory {mem} length {n}', start + f'''
                if(deflateInit2(&s,6,8,{bits},{mem},0)!=Z_OK)return 22;
                ok=deflateBound(&s,{n})=={value};''' + finish
    for bits, before, after, kept in [(15, 13, 13, 17), (31, 25, 13, 25), (-15, 7, 7, 7)]:
        yield 'deflateBound', f'window {bits} before and after trailer and reset', start + f'''
            if(deflateInit2(&s,6,8,{bits},8,0))return 27;
            provide(&s,sample,30);
            ok=deflateBound(&s,0)=={before} && deflate(&s,Z_FINISH)==Z_STREAM_END &&
               deflateBound(&s,0)=={after} && !deflateResetKeep(&s) && deflateBound(&s,0)=={kept} &&
               !deflateReset(&s) && deflateBound(&s,0)=={before};''' + finish
    for size in (0, 32768, 40000):
        yield 'deflateSetDictionary', f'preserve tail and checksum of {size} bytes', init + f'''
            static Bytef source[40000];
            for(unsigned i=0;i<{size};i++)source[i]=(Bytef)(i*17+i/11);
            unsigned n=99;
            ok=!deflateSetDictionary(&s,source,{size}) && s.total_in=={min(size,32768)} &&
               s.adler==adler32(1,source,{size}) && !deflateGetDictionary(&s,history,&n) &&
               n=={min(size,32768)} && !memcmp(history,source+{max(size-32768,0)},n);''' + finish
    yield 'deflateBound', 'no stream', 'ok=deflateBound(NULL,0)==13 && deflateBound(NULL,999999)==1130867;'
    yield 'deflateEnd', 'live allocator and repeated close', start + '''
        s.opaque=&live; s.zalloc=tracked_alloc; s.zfree=tracked_free;
        ok=deflateInit(&s,6)==Z_OK && live>0 && deflateEnd(&s)==Z_OK && !live &&
           !s.state && deflateEnd(&s)==Z_STREAM_ERROR;'''
    yield 'deflateEnd', 'unfinished input', linked + '''
        ok=deflate(&s,Z_NO_FLUSH)==Z_OK && deflateEnd(&s)==Z_DATA_ERROR && !s.state;'''
    for key in ('deflateReset', 'deflateResetKeep'):
        length = 30 if key.endswith('Keep') else 0
        for flush in ('Z_NO_FLUSH', 'Z_FINISH'):
            yield key, 'reset after ' + flush, linked + f'''
                int r=deflate(&s,{flush}); unsigned n=81;
                Bytef *in=s.next_in,*out=s.next_out; uInt left=s.avail_out;
                ok=r=={int(flush == 'Z_FINISH')} && {key}(&s)==Z_OK && !s.total_in && !s.total_out &&
                   s.next_in==in && s.next_out==out && s.avail_out==left && !s.avail_in &&
                   s.data_type==Z_UNKNOWN && s.adler==1 && !s.msg &&
                   deflateGetDictionary(&s,history,&n)==Z_OK && n=={length} && !memcmp(history,sample,n);''' + finish
    yield 'deflateReset', 'encode another independent stream', linked + '''
        ok=deflate(&s,Z_FINISH)==Z_STREAM_END && deflateReset(&s)==Z_OK;
        provide(&s,sample+3,11);ok=ok && deflate(&s,Z_FINISH)==Z_STREAM_END &&
           matches(output,s.total_out,sample+3,11);''' + finish
    yield 'deflateGetDictionary', 'size, content and null outputs', linked + '''
        unsigned n=70; ok=deflate(&s,Z_NO_FLUSH)==Z_OK && deflateGetDictionary(&s,NULL,&n)==Z_OK && n==30 &&
           deflateGetDictionary(&s,history,NULL)==Z_OK && !memcmp(history,sample,n) &&
           deflateGetDictionary(&s,NULL,NULL)==Z_OK && deflate(&s,Z_FINISH)==Z_STREAM_END;''' + finish
    yield 'deflateGetDictionary', 'full flush clears history', linked + '''
        unsigned n=70; ok=deflate(&s,Z_FULL_FLUSH)==Z_OK && deflateGetDictionary(&s,NULL,&n)==Z_OK && !n &&
            deflate(&s,Z_FINISH)==Z_STREAM_END;''' + finish
    for bits in (-15,15,31):
        setup = start + f'if(deflateInit2(&s,6,8,{bits},8,0))return 23;'
        if bits == 31:
            check = 'ok=deflateSetDictionary(&s,sample,15)==Z_STREAM_ERROR && !s.total_in;'
        else:
            checksum = '1' if bits < 0 else 'adler32(1,sample,15)'
            check = f'''unsigned n=0; ok=deflateSetDictionary(&s,sample,15)==Z_OK && s.total_in==15 &&
                s.adler=={checksum} && deflateGetDictionary(&s,history,&n)==Z_OK && n==15 && !memcmp(history,sample,n);
                provide(&s,sample,30); ok=ok && deflate(&s,Z_FINISH)==Z_STREAM_END && s.total_in==45;'''
        yield 'deflateSetDictionary', f'window {bits}', setup + check + finish
    yield 'deflateSetDictionary', 'late dictionary and null data', linked + '''
        ok=deflateSetDictionary(&s,NULL,0)==Z_STREAM_ERROR && deflate(&s,Z_NO_FLUSH)==Z_OK &&
           deflateSetDictionary(&s,sample,15)==Z_STREAM_ERROR && deflate(&s,Z_FINISH)==Z_STREAM_END;''' + finish
    yield 'deflatePending', 'header held during output starvation', linked + '''
        unsigned pending=7; int bits=19; s.avail_out=1;
        ok=deflate(&s,Z_NO_FLUSH)==Z_OK && !s.total_in && s.total_out==1 && output[0]==120 &&
           deflatePending(&s,&pending,&bits)==Z_OK && pending==1 && !bits && deflatePending(&s,NULL,NULL)==Z_OK;
        s.avail_out=511; ok=ok && deflate(&s,Z_FINISH)==Z_STREAM_END && matches(output,s.total_out,sample,30);''' + finish
    for width in (0, 1, 6, 8, 13, 16):
        yield 'deflatePrime', f'insert {width} bits', start + f'''
            if(deflateInit2(&s,6,8,-15,8,0))return 24;
            unsigned pending=9; int bits=99;provide(&s,NULL,0);
            ok=deflatePrime(&s,{width},0xabcd)==Z_OK && deflatePending(&s,&pending,&bits)==Z_OK &&
               pending=={width//8} && bits=={width%8} && deflate(&s,Z_FINISH)==Z_STREAM_END;
            unsigned value=(0xabcdu&((1u<<{width})-1))|(3u<<{width});
            if(s.total_out!={(width+17)//8})ok=0;
            for(unsigned i=0;i<s.total_out;i++)if(output[i]!=(Bytef)(value>>(8*i)))ok=0;''' + finish
    yield 'deflateCopy', 'independent branches after buffered input', init + '''
        z_stream other={0};Bytef second[512];provide(&s,sample,15);
        ok=deflate(&s,Z_NO_FLUSH)==Z_OK && deflateCopy(&other,&s)==Z_OK && other.state!=s.state;
        if(!ok)return 25;
        memcpy(second,output,s.total_out);other.next_out=second+s.total_out;
        s.avail_in=15; other.next_in=sample; other.avail_in=4;
        ok=deflate(&s,Z_FINISH)==Z_STREAM_END && matches(output,s.total_out,sample,30) && deflateEnd(&s)==Z_OK &&
           deflate(&other,Z_FINISH)==Z_STREAM_END && matches(second,other.total_out,sample,19) && deflateEnd(&other)==Z_OK;'''
    yield 'deflateParams', 'switch mode after input', linked + '''
        ok=deflate(&s,Z_NO_FLUSH)==Z_OK && deflateParams(&s,1,Z_RLE)==Z_OK && s.total_out>2 &&
           deflate(&s,Z_FINISH)==Z_STREAM_END && matches(output,s.total_out,sample,30);''' + finish
    yield 'deflateParams', 'short output and retry', linked + '''
        ok=deflate(&s,Z_NO_FLUSH)==Z_OK;s.avail_out=0;
        ok=ok && deflateParams(&s,1,Z_FILTERED)==Z_BUF_ERROR;s.avail_out=500;
        ok=ok && deflateParams(&s,1,Z_FILTERED)==Z_OK && deflate(&s,Z_FINISH)==Z_STREAM_END &&
           matches(output,s.total_out,sample,30);''' + finish
    yield 'deflateParams', 'invalid options', init + '''
        ok=deflateParams(&s,-2,0)==Z_STREAM_ERROR && deflateParams(&s,10,0)==Z_STREAM_ERROR &&
           deflateParams(&s,6,5)==Z_STREAM_ERROR;''' + finish
    yield 'deflateTune', 'tuned match search round trip', linked + '''
        ok=deflateTune(&s,3,4,8,12)==Z_OK && deflate(&s,Z_FINISH)==Z_STREAM_END &&
           matches(output,s.total_out,sample,30);''' + finish
    yield 'deflateSetHeader', 'gzip metadata and header CRC', start + '''
        if(deflateInit2(&s,6,8,31,8,0))return 26;
        gz_header h={0}; Bytef extra[]={9,8},name[]="abc",comment[]="end";
        h.time=0x12345678; h.os=7; h.text=1; h.extra=extra; h.extra_len=2; h.name=name; h.comment=comment; h.hcrc=1;
        provide(&s,sample,30);
        ok=deflateSetHeader(&s,&h)==Z_OK && deflateBound(&s,0)==39 && deflate(&s,Z_FINISH)==Z_STREAM_END &&
           s.total_out>32 && output[0]==31 && output[1]==139 && output[2]==8 && output[3]==31 &&
           output[4]==120 && output[7]==18 && output[9]==7 && output[10]==2 && !output[11] &&
           !memcmp(output+12,extra,2) && !memcmp(output+14,name,4) && !memcmp(output+18,comment,4) &&
           (output[22]+256*output[23])==(crc32(0,output,22)&65535) && s.adler==crc32(0,sample,30);''' + finish
    yield 'deflateSetHeader', 'reject zlib wrapper', init + 'ok=deflateSetHeader(&s,NULL)==Z_STREAM_ERROR;' + finish
    for name, args in [('deflate', ',Z_FINISH'), ('deflateEnd', ''), ('deflateReset', ''), ('deflateResetKeep', ''),
                       ('deflateGetDictionary', ',history,NULL'), ('deflateSetDictionary', ',sample,10'),
                       ('deflatePending', ',NULL,NULL'), ('deflatePrime', ',6,0'), ('deflateParams', ',1,0'),
                       ('deflateTune', ',4,5,6,7'), ('deflateSetHeader', ',NULL'), ('deflateCopy', ',NULL')]:
        yield name, 'uninitialized stream', start + f'ok={name}(&s{args})==Z_STREAM_ERROR;'
