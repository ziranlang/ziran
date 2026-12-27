"""Offline Android resolver question encoding and comparison."""


def declarations():
    yield '''#include <arpa/nameser.h>
    #include <resolv.h>
    #ifdef __ANDROID__
    extern int __res_nameinquery(const char *, int, int, const u_char *, const u_char *);
    extern int __res_queriesmatch(const u_char *, const u_char *, const u_char *, const u_char *);
    #endif
    static const u_char pair[]={0,1,1,0,0,2,0,0,0,0,0,0,
        1,'a',3,'c','o','m',0,0,1,0,1, 1,'b',192,14,0,28,0,3};
    static const u_char swapped[]={2,3,129,128,0,2,0,0,0,0,0,0,
        1,'B',3,'c','O','m',0,0,28,0,3, 1,'A',192,14,0,1,0,1};'''


def checks():
    # Each expected packet starts immediately after the random two-byte ID.
    for opcode, name, data, packet in [
            (0, 'a', '', '01000001000000000000016100001c0003'),
            (0, 'a.', '', '01000001000000000000016100001c0003'),
            (0, '.', '', '0100000100000000000000001c0003'),
            (0, '', '', '0100000100000000000000001c0003'),
            (0, 'a.b', '', '010000010000000000000161016200001c0003'),
            (0, 'AbC', 'ignore', '010000010000000000000341624300001c0003'),
            (1, 'a', '', '0900000000010000000000001c0003000000000000'),
            (1, 'a', 'b.a', '0900000000010000000000001c0003000000000003622e61'),
            (4, 'a', '', '21000001000000000000016100001c0003'),
            (4, 'a', 'a', '21000001000000000001016100001c0003c00c000a0003000000000000'),
            (4, 'a', 'b.a', '21000001000000000001016100001c00030162c00c000a0003000000000000')]:
        expected = ','.join(map(str, bytes.fromhex(packet)))
        payload = f'(const u_char*)"{data}"' if data else 'NULL'
        yield 'res_mkquery', f'opcode {opcode} name {name!r} data {data!r}', f'''
            u_char out[80], expected[]={{{expected}}}; memset(out,83,sizeof out);
            int n=res_mkquery({opcode},"{name}",3,28,{payload},{len(data)},NULL,out,sizeof out);
            ok=n==sizeof expected+2 && !memcmp(out+2,expected,sizeof expected) && out[n]==83;'''
    for size in (0, 10, 11, 12, 15, 16, 18, 19, 20, 21, 22):
        expected = 21 if size >= 22 else -1
        yield 'res_mkquery', f'capacity {size}', f'''
            u_char out[32]; memset(out,83,sizeof out);
            int n=res_mkquery(ns_o_query,"x.y.",1,1,NULL,0,NULL,out,{size});
            ok=n=={expected} && out[{size}]==83;
            if ({size}<12) ok=ok && out[0]==83;
            else ok=ok && out[2]==1 && out[5]==(n>0);'''
    for op, name in [(2, 'x'), (3, 'x'), (5, 'a'), (0, 'x..y'), (0, 'a' * 64)]:
        yield 'res_mkquery', f'reject opcode {op} name {name}', f'''
            u_char out[96]; ok=res_mkquery({op},"{name}",1,1,NULL,0,NULL,out,sizeof out)==-1;'''
    yield 'res_mkquery', 'successive transaction identifiers', '''
        u_char a[64],b[64];
        ok=res_mkquery(0,"a",1,1,NULL,0,NULL,a,sizeof a)==19 &&
           res_mkquery(0,"a",1,1,NULL,0,NULL,b,sizeof b)==19 &&
           memcmp(a,b,2) && !memcmp(a+2,b+2,17);'''
    for name, kind, cls, found in [('A.com.', 1, 1, 1), ('a.COM', 1, 1, 1), ('b.com', 28, 3, 1),
                                   ('b.com.', 28, 1, 0), ('b.com', 1, 3, 0), ('com', 1, 1, 0),
                                   ('missing', 1, 1, 0), ('a.com', 255, 1, 0), ('a.com', 1, 255, 0)]:
        yield '__res_nameinquery', f'{name} type {kind} class {cls}', f'''
            ok=__res_nameinquery("{name}",{kind},{cls},pair,pair+sizeof pair)=={found};'''
    for size in (12, 14, 18, 19, 22, 23, 26, 27, 30):
        yield '__res_nameinquery', f'truncated at {size}', f'''
            ok=__res_nameinquery("b.com",28,3,pair,pair+{size})==-1;'''
    for label, change, result in [('reordered compressed names', '', 1), ('different name', "b[13]='x';", 0),
                                  ('different class', 'b[22]=1;', 0), ('different type', 'b[20]=1;', 0),
                                  ('different count', 'b[5]=1;', 0), ('two empty questions', 'a[5]=b[5]=0;', 1),
                                  ('both updates', 'a[2]=b[2]=40; b[5]=0;', 1)]:
        yield '__res_queriesmatch', label, f'''
            u_char a[sizeof pair],b[sizeof swapped]; memcpy(a,pair,sizeof a);memcpy(b,swapped,sizeof b);
            {change}
            ok=__res_queriesmatch(a,a+sizeof a,b,b+sizeof b)=={result} &&
               __res_queriesmatch(b,b+sizeof b,a,a+sizeof a)=={result};'''
    for size in (12, 19, 23, 27, 30):
        yield '__res_queriesmatch', f'ordered truncation at {size}', f'''
            int first=__res_queriesmatch(pair,pair+{size},pair,pair+sizeof pair);
            int second=__res_queriesmatch(pair,pair+sizeof pair,pair,pair+{size});
            ok=first==-1 && second==1;'''
