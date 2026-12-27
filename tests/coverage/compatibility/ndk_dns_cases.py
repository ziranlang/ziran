"""Check DNS message encoding and parsing with local wire-format records."""


def declarations():
    yield '#include <arpa/nameser.h>'
    yield '#include <resolv.h>'
    yield '''
#ifdef __ANDROID__
extern int __dn_count_labels(const char *);
extern int __dn_skipname(const unsigned char *, const unsigned char *);
#endif
static const unsigned char packet[] = {
    0xab,0xcd,0x85,0x80,0,1,0,1,0,0,0,0,
    3,'w','w','w',2,'E','x',0,0,1,0,1,
    0xc0,12,0,1,0,1,0,0,1,44,0,4,192,0,2,7
};'''


def checks():
    for bits in (16, 32):
        size = bits // 8
        for value in (0, (1 << bits) - 1, 0x89abcdef & ((1 << bits) - 1)):
            data = ','.join(map(str, value.to_bytes(size, 'big')))
            yield f'ns_get{bits}', str(value), (
                f'unsigned char a[]={{64,{data}}}; ok=ns_get{bits}(a+1)=={value}U;')
            yield f'ns_put{bits}', str(value), (
                f'unsigned char a[]={{64,{data},33}}, b[{size+2}]={{64}}; b[{size+1}]=33; '
                f'ns_put{bits}({value}U,b+1); ok=!memcmp(a,b,sizeof a);')
    for ttl, text in [(0, '0S'), (60, '1M'), (61, '1m1s'), (3600, '1H'), (86400, '1D'),
                      (604800, '1W'), (788645, '1w2d3h4m5s')]:
        yield 'ns_format_ttl', str(ttl), (
            f'char s[32]; ok=ns_format_ttl({ttl},s,sizeof s)=={len(text)} && !strcmp(s,"{text}");')
    yield 'ns_format_ttl', 'no room for terminator', 'char s[4]; ok=ns_format_ttl(61,s,4)==-1;'
    for name, canon in [('', '.'), ('.', '.'), ('Ex.A.', 'Ex.A.'), ('ex', 'ex.'), (r'a\\.', r'a\\..')]:
        yield 'ns_makecanon', repr(name), (
            f'char s[64]; ok=!ns_makecanon("{name}",s,sizeof s) && !strcmp(s,"{canon}");')
    yield 'ns_makecanon', 'insufficient space', (
        'char s[4]; errno=0; ok=ns_makecanon("ex.",s,4)==-1 && errno==EMSGSIZE;')
    for a, b, e in [('ex', 'Ex.', 1), ('x.y', 'X.z.', 0), ('', '. ', 0), ('a', 'a.b', 0)]:
        yield 'ns_samename', f'{a} versus {b}', f'ok=ns_samename("{a}","{b}")=={e};'
    for name, count in [('', 0), ('.', 1), ('one', 1), ('a.b.', 2), ('*.ex.net', 2)]:
        yield '__dn_count_labels', repr(name), f'ok=__dn_count_labels("{name}")=={count};'
    for name, wire, absolute in [('', [0], 0), ('.', [0], 1), ('Ex.', [2, 69, 120, 0], 1),
                                 ('www.Ex', [3, 119, 119, 119, 2, 69, 120, 0], 0),
                                 (r'a\\.b', [3, 97, 46, 98, 0], 0), (r'a\\000\\255', [3, 97, 0, 255, 0], 0)]:
        start = 'unsigned char a[]={' + ','.join(map(str, wire)) + '}, b[32]; '
        yield 'ns_name_pton', repr(name), start + (
            f'ok=ns_name_pton("{name}",b,32)=={absolute} && !memcmp(a,b,sizeof a);')
        shown = name.rstrip('.') or '.'
        yield 'ns_name_ntop', repr(name), start + (
            f'char s[64]; ok=ns_name_ntop(a,s,64)==(int)sizeof("{shown}") && !strcmp(s,"{shown}");')
        for sym, call in [('ns_name_pack', 'ns_name_pack(a,b,32,NULL,NULL)'),
                          ('ns_name_compress', f'ns_name_compress("{name}",b,32,NULL,NULL)'),
                          ('__dn_comp', f'dn_comp("{name}",b,32,NULL,NULL)')]:
            yield sym, repr(name), start + f'ok={call}==sizeof a && !memcmp(a,b,sizeof a);'
    for name in ['a..b', '.b', 'u' * 64, r'a\\1', r'a\\256']:
        yield 'ns_name_pton', repr(name), (
            f'unsigned char b[128]; errno=0; ok=ns_name_pton("{name}",b,sizeof b)==-1 && errno==EMSGSIZE;')
    yield 'ns_name_ntop', 'short output', (
        'char b[6]; errno=0; ok=ns_name_ntop(packet+12,b,sizeof b)==-1 && errno==EMSGSIZE;')
    yield 'ns_name_ntol', 'case normalized wire name', (
        'unsigned char b[8], v[]={3,119,119,119,2,101,120,0}; '
        'ok=ns_name_ntol(packet+12,b,8)==8 && !memcmp(b,v,8);')
    yield 'ns_name_ntol', 'short output', (
        'unsigned char b[5]; errno=0; ok=ns_name_ntol(packet+12,b,5)==-1 && errno==EMSGSIZE;')
    for start, size in [(12, 8), (24, 2)]:
        args = f'packet,packet+sizeof packet,packet+{start}'
        label = f'offset {start}'
        yield 'ns_name_unpack', label, (
            f'unsigned char b[16]; ok=ns_name_unpack({args},b,16)=={size} && !memcmp(b,packet+12,8);')
        for sym in ['ns_name_uncompress', 'dn_expand']:
            yield sym, label, f'char s[32]; ok={sym}({args},s,32)=={size} && !strcmp(s,"www.Ex");'
        yield 'ns_name_skip', label, (f'const unsigned char *p=packet+{start}; '
                                     f'ok=!ns_name_skip(&p,packet+sizeof packet) && p==packet+{start+size};')
        yield '__dn_skipname', label, f'ok=__dn_skipname(packet+{start},packet+sizeof packet)=={size};'
    for label, data in [('cycle', '192,0'), ('invalid offset', '192,88'), ('truncated label', '3,97,98')]:
        for sym in ['ns_name_unpack', 'ns_name_uncompress', 'dn_expand']:
            kind = 'unsigned char' if sym == 'ns_name_unpack' else 'char'
            yield sym, label, (f'unsigned char a[]={{{data}}}; {kind} b[32]; errno=0; '
                               f'ok={sym}(a,a+sizeof a,a,b,sizeof b)==-1 && errno==EMSGSIZE;')
    yield 'ns_name_skip', 'short pointer', (
        'const unsigned char *p=packet+24; ok=ns_name_skip(&p,packet+25)==-1 && p==packet+24;')
    yield '__dn_skipname', 'short pointer', 'ok=__dn_skipname(packet+24,packet+25)==-1;'
    yield 'ns_name_rollback', 'discard compression pointers from offset 16', (
        'const unsigned char *p[]={packet,packet+12,packet+16,packet+24,NULL}; '
        'ns_name_rollback(packet+16,p,p+5); ok=p[0]==packet && p[1]==packet+12 && !p[2];')
    for sym, src in [('ns_name_pack', 'packet+12'), ('ns_name_compress', '"www.Ex"'), ('__dn_comp', '"www.Ex"')]:
        ident = 'dn_comp' if sym == '__dn_comp' else sym
        qual = '' if sym == '__dn_comp' else 'const '
        yield sym, 'pointer to earlier suffix', (
            f'unsigned char b[48]={{2,69,120,0}}; {qual}unsigned char *p[]={{b,b,NULL,NULL,NULL}}; '
            f'ok={ident}({src},b+4,44,p,p+5)==6 && !memcmp(b+4,packet+12,4) && b[8]==192 && b[9]==0;')
    yield 'ns_initparse', 'one question and one answer', (
        'ns_msg m; ok=!ns_initparse(packet,sizeof packet,&m) && ns_msg_id(m)==0xabcd && '
        'ns_msg_size(m)==sizeof packet && ns_msg_count(m,ns_s_qd)==1 && ns_msg_count(m,ns_s_an)==1 '
        '&& !ns_msg_count(m,ns_s_ns) && !ns_msg_count(m,ns_s_ar);')
    for size in [0, 11, 12, 23, 24, 39]:
        yield 'ns_initparse', f'truncated at {size}', (
            f'ns_msg m; errno=0; ok=ns_initparse(packet,{size},&m)==-1 && errno==EMSGSIZE;')
    for flag, bit in [('qr', 1), ('opcode', 0), ('aa', 1), ('tc', 0), ('rd', 1), ('ra', 1), ('rcode', 0)]:
        yield 'ns_msg_getflag', flag, ('ns_msg m; ok=!ns_initparse(packet,sizeof packet,&m) && '
                                       f'ns_msg_getflag(m,ns_f_{flag})=={bit};')
    for sec, start, size in [('qd', 12, 12), ('an', 24, 16)]:
        yield 'ns_skiprr', sec, f'ok=ns_skiprr(packet+{start},packet+sizeof packet,ns_s_{sec},1)=={size};'
        yield 'ns_skiprr', sec+' truncated', (
            f'ok=ns_skiprr(packet+{start},packet+{start+size-1},ns_s_{sec},1)==-1;')
    rr = 'ns_msg m; ns_rr rr; ok=!ns_initparse(packet,sizeof packet,&m) && '
    yield 'ns_parserr', 'read question', rr + (
        '!ns_parserr(&m,ns_s_qd,0,&rr) && !strcmp(ns_rr_name(rr),"www.Ex") && '
        'ns_rr_type(rr)==ns_t_a && ns_rr_class(rr)==ns_c_in && !ns_rr_rdlen(rr) && !ns_rr_ttl(rr);')
    yield 'ns_parserr', 'compressed answer then end', rr + (
        '!ns_parserr(&m,ns_s_an,-1,&rr) && !strcmp(ns_rr_name(rr),"www.Ex") && '
        'ns_rr_type(rr)==ns_t_a && ns_rr_class(rr)==ns_c_in && ns_rr_ttl(rr)==300 && '
        'ns_rr_rdlen(rr)==4 && !memcmp(ns_rr_rdata(rr),packet+36,4) && ns_parserr(&m,ns_s_an,-1,&rr)==-1;')
    yield 'ns_parserr', 'out of range index', rr + 'ns_parserr(&m,ns_s_an,1,&rr)==-1 && errno==ENODEV;'
    yield 'ns_name_pton', '255-byte wire name', (
        'char name[254]; unsigned char wire[255]; memset(name,97,253); '
        'name[63]=name[127]=name[191]=46; name[253]=0; '
        'ok=!ns_name_pton(name,wire,sizeof wire) && wire[192]==61 && !wire[254];')
    yield 'ns_name_pton', 'name exceeds wire limit', (
        'char name[255]; unsigned char wire[512]; memset(name,97,254); '
        'name[63]=name[127]=name[191]=46; name[254]=0; '
        'ok=ns_name_pton(name,wire,sizeof wire)==-1 && errno==EMSGSIZE;')
    for sym in ('ns_name_uncompress', 'dn_expand'):
        text = '.' if sym == 'ns_name_uncompress' else ''
        yield sym, 'root presentation', (f'char s[4]; ok={sym}(packet,packet+40,packet+19,s,4)==1 '
                                         f'&& !strcmp(s,"{text}");')
    yield 'ns_name_compress', 'reuse suffix with different case', (
        'unsigned char b[48]; const unsigned char *p[]={b,NULL,NULL,NULL,NULL}; '
        'ok=ns_name_compress("www.Ex",b,48,p,p+5)==8 && p[1]==b && !p[2] && '
        'ns_name_compress("a.ex.",b+8,40,p,p+5)==4 && b[8]==1 && b[9]==97 && b[10]==192 && b[11]==4;')
    yield 'ns_name_pack', 'failed pack leaves pointer table unchanged', (
        'unsigned char b[48]; const unsigned char *p[]={b,NULL,NULL,NULL}; '
        'ok=ns_name_pack(packet+12,b,6,p,p+4)==-1 && errno==EMSGSIZE && !p[1];')
    yield 'ns_msg_getflag', 'multi-bit opcode and response code', (
        'unsigned char b[12]={0,0,0x2a,0x35}; ns_msg m; ok=!ns_initparse(b,12,&m) && '
        'ns_msg_getflag(m,ns_f_opcode)==5 && ns_msg_getflag(m,ns_f_rcode)==5 && '
        'ns_msg_getflag(m,ns_f_ad)==1 && ns_msg_getflag(m,ns_f_cd)==1;')
    yield 'ns_parserr', 'seek to second record, back to first and advance', (
        'unsigned char b[56]; memcpy(b,packet,40); memcpy(b+40,packet+24,16); b[7]=2; b[55]=99; '
        'ns_msg m; ns_rr rr; ok=!ns_initparse(b,56,&m) && !ns_parserr(&m,ns_s_an,1,&rr) && '
        'ns_rr_rdata(rr)[3]==99 && !ns_parserr(&m,ns_s_an,0,&rr) && ns_rr_rdata(rr)[3]==7 && '
        '!ns_parserr(&m,ns_s_an,-1,&rr) && ns_rr_rdata(rr)[3]==99;')
