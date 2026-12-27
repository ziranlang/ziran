"""Independent stored, fixed and dynamic streams, including optional gzip fields."""


# Keep wire inputs stable across versions of the host encoder. Fixed, preset and
# gzip decode to "abracadabra " followed by 100 copies of 'a'.
VECTORS = {
    'fixed': '789c4b4c2a4a4c4e4c4904520a89740000561c2a59',
    'preset': '78bb1e89047e4b4c2a4a4c4e4c01510a89740000561c2a59',
    'dynamic': ('789cedcdd51580300c00c04aa4095ae5e1fb6fc9167cf51638e3682c8f469bf9ae0b3807'
                '616e3b665fe55d950048259e5c7183238d81c8e2906fd94ca2abcc6aade7a9be905c094f'
                '13f41e65590f2ad0748f03233268ba42a388679e844dfffad7bfdfbf0f5d8130d2'),
    'gz': ('1f8b081f2a0000000403040001020304616263646500776f726400c681'
           '4b4c2a4a4c4e4c4904520a8974000021c4ea9870000000'),
    'stored': '010300fcff616263',
}


def declarations():
    yield '#include <zlib.h>'
    for name, data in VECTORS.items():
        yield 'static Bytef ' + name + '[]={' + ','.join(map(str, bytes.fromhex(data))) + '};'
    yield '''static Bytef plain[1100], other[1100], history[32768];
    static void input(z_stream *s, Bytef *src, unsigned size) {
        s->next_in=src; s->avail_in=size; s->next_out=plain; s->avail_out=sizeof plain;
    }
    static int payload(Bytef *p, unsigned n) {
        if(n==3)return !memcmp(p,"abc",3);
        if(n==1000){for(unsigned i=0;i<n;i++)if(p[i]!=(i*i+i%7)%32)return 0;return 1;}
        if(n!=112 || memcmp(p,"abracadabra ",12))return 0;
        for(unsigned i=12;i<n;i++)if(p[i]!='a')return 0;
        return 1;
    }
    static int split(Bytef *src,unsigned size,int w,unsigned feed,unsigned space,unsigned expected) {
        z_stream s={0}; if(inflateInit2(&s,w)!=Z_OK)return 0;
        input(&s,src,0); s.avail_out=0;memset(plain,0xde,sizeof plain);
        int r=Z_OK,good=1;
        for(int i=0;i<2000 && r==Z_OK;i++){
            if(!s.avail_in){unsigned left=size-s.total_in;s.avail_in=left<feed?left:feed;}
            if(!s.avail_out)s.avail_out=space;
            r=inflate(&s,Z_NO_FLUSH);
            if(s.next_in!=src+s.total_in || s.next_out!=plain+s.total_out || s.total_in>size ||
               s.total_out>expected){good=0;break;}
        }
        good=good && r==Z_STREAM_END && s.total_in==size && !s.avail_in && s.total_out==expected &&
             payload(plain,expected) && plain[expected]==0xde && inflate(&s,Z_NO_FLUSH)==Z_STREAM_END;
        return inflateEnd(&s)==Z_OK && good;
    }
    static voidpf deny(voidpf op,uInt n,uInt size){int *p=op;(*p)++;return NULL;}
    static void release(voidpf op,voidpf p){int *count=op;(*count)+=100;}
    static int live;
    static voidpf create(voidpf op,uInt n,uInt size){voidpf p=calloc(n,size);if(p)live++;return p;}
    static void drop(voidpf op,voidpf p){if(p)live--;free(p);}'''


def checks():
    start = 'z_stream s={0};'
    init = start + 'if(inflateInit(&s))return 31;'
    raw = start + 'if(inflateInit2(&s,-15))return 32;'
    auto = start + 'if(inflateInit2(&s,47))return 33;'
    linked = init + 'input(&s,fixed,sizeof fixed);'
    close = 'if(inflateEnd(&s))ok=0;'
    for symbol, args in [('inflateInit_', ''), ('inflateInit2_', '15,')]:
        for label, ver, size in [('null version', 'NULL', 'sizeof s'), ('wrong major', '"2"', 'sizeof s'),
                                 ('wrong size', 'ZLIB_VERSION', 'sizeof s+1')]:
            yield symbol, label, start + f'ok={symbol}(&s,{args}{ver},{size})==Z_VERSION_ERROR && !s.state;'
        yield symbol, 'allocator failure', start + f'''
            int calls=0;s.opaque=&calls;s.zalloc=deny;s.zfree=release;
            ok={symbol}(&s,{args}ZLIB_VERSION,sizeof s)==Z_MEM_ERROR && !s.state && calls==1;'''
    yield 'inflateInit_', 'defaults and counters', start + '''
        s.total_in=21;s.total_out=34;s.data_type=77;s.msg="initial";
        ok=inflateInit(&s)==Z_OK && s.zalloc && s.zfree && s.state && !s.total_in && !s.total_out &&
           !s.msg && s.adler==1 && s.data_type==77;''' + close
    for w in (-17, -16, -15, -8, -7, -1, 0, 1, 7, 8, 9, 15, 16, 17, 23, 24, 31, 32, 33, 39, 40, 47, 48):
        valid = -15 <= w <= -8 or w in (0, 16, 32) or 8 <= w <= 15 or 24 <= w <= 31 or 40 <= w <= 47
        adler = 77 if w < 0 else 0 if 16 <= w < 32 else 1
        setup = start + f's.adler=77;int r=inflateInit2(&s,{w});'
        yield 'inflateInit2_', f'window {w}', setup + (f'ok=!r && s.state && s.adler=={adler};' + close
                                                       if valid else 'ok=r==Z_STREAM_ERROR && !s.state;')
    for key, w, expected in [('stored', -15, 3), ('fixed', 0, 112), ('fixed', 47, 112), ('fixed+2', -15, 112),
                             ('dynamic', 15, 1000), ('gz', 31, 112), ('gz', 47, 112)]:
        size = 'sizeof fixed-6' if key == 'fixed+2' else 'sizeof ' + key
        for feed, space in [(1, 1), (2, 17), (13, 3), (200, 1024)]:
            yield 'inflate', f'{key} window {w} in {feed} out {space}', f'ok=split({key},{size},{w},{feed},{space},{expected});'
    yield 'inflate', 'trailing bytes and end', linked + '''
        Bytef bytes[25];memcpy(bytes,fixed,21);memset(bytes+21,42,4);input(&s,bytes,25);
        ok=inflate(&s,Z_FINISH)==Z_STREAM_END && s.avail_in==4 && s.next_in==bytes+21 && s.total_in==21 &&
           s.total_out==112 && s.adler==0x561c2a59 && payload(plain,112) && s.data_type==64;''' + close
    yield 'inflate', 'finish with short output', linked + '''
        s.avail_out=5; ok=inflate(&s,Z_FINISH)==Z_BUF_ERROR && s.total_out==5 && !s.avail_out && s.adler==0x5ed01fa;
        s.avail_out=107;ok=ok && inflate(&s,Z_FINISH)==Z_STREAM_END && !s.avail_out && payload(plain,112);''' + close
    yield 'inflate', 'empty input and pointers', init + '''
        ok=inflate(&s,Z_NO_FLUSH)==Z_STREAM_ERROR;s.next_out=plain;s.avail_out=8;
        ok=ok && inflate(&s,Z_NO_FLUSH)==Z_BUF_ERROR;s.avail_in=1;
        ok=ok && inflate(&s,Z_NO_FLUSH)==Z_STREAM_ERROR;''' + close
    for label, setup, source, index, mask, message in [
        ('header', init, 'fixed', 1, 1, 'incorrect header check'),
        ('adler', init, 'fixed', 20, 1, 'incorrect data check'),
        ('block', raw, 'stored', 0, 6, 'invalid block type'),
        ('length', raw, 'stored', 3, 1, 'invalid stored block lengths'),
        ('gzip flags', auto, 'gz', 3, 32, 'unknown header flags set'),
        ('gzip header crc', auto, 'gz', 28, 1, 'header crc mismatch'),
        ('gzip data crc', auto, 'gz', 44, 1, 'incorrect data check'),
        ('gzip length', auto, 'gz', 51, 1, 'incorrect length check')]:
        yield 'inflate', 'reject ' + label, setup + f'''
            Bytef bytes[128];memcpy(bytes,{source},sizeof {source});bytes[{index}]^={mask};input(&s,bytes,sizeof {source});
            ok=inflate(&s,0)==Z_DATA_ERROR && s.msg && !strcmp(s.msg,"{message}") && inflate(&s,0)==Z_DATA_ERROR;''' + close
    for flush in ('Z_BLOCK', 'Z_TREES'):
        tree = 'ok=ok && inflate(&s,Z_TREES)==Z_OK && s.total_in==3 && s.data_type==325;' if flush == 'Z_TREES' else ''
        yield 'inflate', 'boundary ' + flush, linked + f'''
            ok=inflate(&s,{flush})==Z_OK && s.total_in==2 && !s.total_out && s.data_type==128;
            {tree}ok=ok && inflate(&s,{flush})==Z_OK && s.total_in==17 && s.data_type==193 &&
               s.total_out==112 && payload(plain,112) && inflate(&s,{flush})==Z_STREAM_END;''' + close
    yield 'inflateCodesUsed', 'dynamic tables and reset', init + '''
        input(&s,dynamic,sizeof dynamic);ok=!inflateCodesUsed(&s) && !inflate(&s,Z_TREES) && !inflate(&s,Z_TREES) &&
        inflateCodesUsed(&s)==66 && s.total_in==25 && s.data_type==321 && inflate(&s,0)==Z_STREAM_END &&
        payload(plain,1000) && !inflateReset(&s) && !inflateCodesUsed(&s);''' + close
    yield 'inflateMark', 'literal and partial match', linked + '''
        s.avail_out=5;ok=inflateMark(&s)==-65536 && inflate(&s,0)==Z_OK && inflateMark(&s)==524288;
        s.avail_out=10;ok=ok && !inflate(&s,0) && inflateMark(&s)==1048578;
        s.avail_out=200;ok=ok && inflate(&s,0)==Z_STREAM_END && inflateMark(&s)==-65536;''' + close
    yield 'inflateMark', 'stored remainder', raw + '''
        input(&s,stored,sizeof stored);s.avail_out=1;ok=!inflate(&s,0) && inflateMark(&s)==-65534;''' + close
    yield 'inflateSetDictionary', 'negotiation and retry', init + '''
        input(&s,preset,sizeof preset);ok=inflate(&s,0)==Z_NEED_DICT && s.adler==0x1e89047e && !s.total_in &&
        s.next_in==preset+6 && inflateSetDictionary(&s,(Bytef*)"wrong",5)==Z_DATA_ERROR &&
        inflate(&s,0)==Z_NEED_DICT && inflateSetDictionary(&s,(Bytef*)"hello world!",12)==Z_OK &&
        inflate(&s,0)==Z_STREAM_END && s.total_in==18 && s.total_out==112 && payload(plain,112);''' + close
    yield 'inflateSetDictionary', 'premature dictionary', init + 'ok=inflateSetDictionary(&s,fixed,10)==Z_STREAM_ERROR;' + close
    yield 'inflateSetDictionary', 'raw preset match', raw + '''
        input(&s,preset+6,sizeof preset-10);ok=!inflateSetDictionary(&s,(Bytef*)"hello world!",12) &&
        inflate(&s,0)==Z_STREAM_END && s.total_out==112 && payload(plain,112);''' + close
    yield 'inflateGetDictionary', 'sliding window', start + '''
        if(inflateInit2(&s,-8))return 34;
        unsigned n=0;for(int i=0;i<550;i++)plain[i]=(Bytef)(i*13);
        ok=!inflateSetDictionary(&s,plain,500) && !inflateSetDictionary(&s,plain+500,50) &&
           !inflateGetDictionary(&s,NULL,&n) && n==256 && !inflateGetDictionary(&s,history,NULL) &&
           !memcmp(history,plain+294,256) && !inflateGetDictionary(&s,NULL,NULL);''' + close
    for name in ('inflateReset', 'inflateResetKeep'):
        n = 0 if name == 'inflateReset' else 10
        yield name, 'partial output and reuse', linked + f'''
            unsigned n=555;s.avail_out=10;ok=!inflate(&s,0) && !inflateGetDictionary(&s,history,&n) && n==10 &&
                !memcmp(history,plain,10) && !{name}(&s) && !s.total_in && !s.total_out && s.adler==1 &&
                s.next_out==plain+10 && !inflateGetDictionary(&s,history,&n) && n=={n};
            input(&s,fixed,sizeof fixed);ok=ok && inflate(&s,0)==Z_STREAM_END && payload(plain,112);''' + close
    yield 'inflateReset2', 'switch wrappers', linked + '''
        ok=inflate(&s,0)==Z_STREAM_END && inflateReset2(&s,17)==Z_STREAM_ERROR && !inflateReset2(&s,31);
        input(&s,gz,sizeof gz);ok=ok && inflate(&s,0)==Z_STREAM_END && s.adler==0x98eac421u && payload(plain,112);''' + close
    yield 'inflateCopy', 'branch inside a match', linked + '''
        z_stream b={0};s.avail_out=15;ok=!inflate(&s,0) && !inflateCopy(&b,&s) && b.state!=s.state;
        if(!ok)return 35;
        memcpy(other,plain,15);b.next_out=other+15;b.avail_out=200;s.avail_out=200;
        ok=ok && inflate(&s,0)==Z_STREAM_END && !inflateEnd(&s) && inflate(&b,0)==Z_STREAM_END &&
           payload(plain,112) && payload(other,112) && !inflateEnd(&b);'''
    for n in (0, 1, 8, 16):
        yield 'inflatePrime', f'prepend {n} bits', raw + f'''
            input(&s,stored+2,sizeof stored-2);ok=!inflatePrime(&s,16,0x1234) && !inflatePrime(&s,-1,0) &&
                !inflatePrime(&s,{n},0x301) && !inflatePrime(&s,{16-n},0x301>>{n}) &&
                inflate(&s,0)==Z_STREAM_END && s.total_in==6 && s.total_out==3 && payload(plain,3);''' + close
    yield 'inflatePrime', 'too many bits', raw + '''
        ok=inflatePrime(&s,17,0)==Z_STREAM_ERROR && !inflatePrime(&s,16,0) && !inflatePrime(&s,16,0) &&
        inflatePrime(&s,1,0)==Z_STREAM_ERROR && !inflatePrime(&s,-1,0);''' + close
    for n in (2, 8):
        yield 'inflateGetHeader', f'gzip limit {n}', auto + f'''
            gz_header h={{0}};Bytef a[9],b[9],c[9];memset(a,99,9);memset(b,99,9);memset(c,99,9);
            h.extra=a;h.name=b;h.comment=c;h.extra_max=h.name_max=h.comm_max={n};h.done=2;input(&s,gz,sizeof gz);
            ok=!inflateGetHeader(&s,&h) && !h.done && inflate(&s,0)==Z_STREAM_END && h.done==1 && h.text==1 &&
                h.time==42 && h.xflags==4 && h.os==3 && h.hcrc==1 && h.extra_len==4 &&
                !memcmp(a,gz+12,{min(n,4)}) && !memcmp(b,"abcde",{min(n,6)}) && !memcmp(c,"word",{min(n,5)}) &&
                a[{n}]==99 && b[{n}]==99 && c[{n}]==99 && payload(plain,112);''' + close
    yield 'inflateGetHeader', 'auto detects zlib', auto + '''
        gz_header h={0};input(&s,fixed,sizeof fixed);ok=!inflateGetHeader(&s,&h) && inflate(&s,0)==Z_STREAM_END && h.done==-1;''' + close
    yield 'inflateGetHeader', 'raw mode', raw + 'gz_header h={0};ok=inflateGetHeader(&s,&h)==Z_STREAM_ERROR;' + close
    yield 'inflateSyncPoint', 'stored length boundary', raw + '''
        input(&s,stored,1);ok=!inflateSyncPoint(&s) && !inflate(&s,0) && inflateSyncPoint(&s)==1;
        s.avail_in=7;ok=ok && inflate(&s,0)==Z_STREAM_END && !inflateSyncPoint(&s);''' + close
    yield 'inflateSync', 'split full flush marker', raw + '''
        Bytef broken[]={7,0,0,255,255,1,3,0,252,255,97,98,99};input(&s,broken,3);
        ok=inflate(&s,0)==Z_DATA_ERROR && inflateSync(&s)==Z_DATA_ERROR && s.total_in==3 &&
           inflateSync(&s)==Z_BUF_ERROR;s.avail_in=10;
        ok=ok && !inflateSync(&s) && s.total_in==5 && s.avail_in==8 && !s.msg &&
           inflate(&s,0)==Z_STREAM_END && payload(plain,3);''' + close
    for enable in (0, 1):
        yield 'inflateValidate', f'corrupt checksum validate {enable}', init + f'''
            Bytef bytes[21];memcpy(bytes,fixed,21);bytes[20]^=1;input(&s,bytes,21);
            ok=!inflateValidate(&s,{enable}) && inflate(&s,0)=={'Z_DATA_ERROR' if enable else 'Z_STREAM_END'} && payload(plain,112);''' + close
        yield 'inflateUndermine', f'reject permissive distances {enable}', raw + f'ok=inflateUndermine(&s,{enable})==Z_DATA_ERROR;' + close
    yield 'inflateEnd', 'free allocated history and prevent reuse', start + '''
        s.zalloc=create;s.zfree=drop;input(&s,fixed,sizeof fixed);s.avail_out=15;
        ok=!inflateInit(&s) && !inflate(&s,0) && live>0 && !inflateEnd(&s) && !live && !s.state &&
            inflateEnd(&s)==Z_STREAM_ERROR;'''
    for key, args in [('inflate', ',0'), ('inflateEnd', ''), ('inflateSync', ''), ('inflateSyncPoint', ''),
                      ('inflatePrime', ',1,0'), ('inflateGetHeader', ',NULL'), ('inflateReset', ''),
                      ('inflateReset2', ',15'), ('inflateResetKeep', ''), ('inflateSetDictionary', ',fixed,1'),
                      ('inflateGetDictionary', ',NULL,NULL'), ('inflateCopy', ',NULL'),
                      ('inflateValidate', ',1'), ('inflateUndermine', ',1')]:
        yield key, 'invalid stream', start + f'ok={key}(&s{args})==Z_STREAM_ERROR;'
    yield 'inflateCodesUsed', 'invalid stream', start + 'ok=inflateCodesUsed(&s)==(unsigned long)-1;'
    yield 'inflateMark', 'invalid stream', start + 'ok=inflateMark(&s)==-65536;'
